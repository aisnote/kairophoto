// analyze.cpp — one file: read, hash, decode small, metadata, features, flags, thumbnail.
#include "core/analyze.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <ctime>
#define XXH_INLINE_ALL
#include <xxhash.h>
#include "TinyEXIF.h"
#include "core/features.hpp"
#include "core/image.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;

Tools find_tools() { return Tools{platform::find_program("ffmpeg"), platform::find_program("ffprobe")}; }

static std::string hex128(XXH128_hash_t h) {
    char b[40];
    snprintf(b, sizeof b, "%016llx%016llx", (unsigned long long)h.high64, (unsigned long long)h.low64);
    return b;
}
static std::string lower(std::string s) { for (auto& c : s) c = char(std::tolower((unsigned char)c)); return s; }

// days since 1970-01-01 of a civil date (Howard Hinnant's algorithm)
static int64_t days_from_civil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + int64_t(doe) - 719468;
}
// "2024:12:01 16:20:34" or "2024-12-01T16:20:34..." -> seconds (wall time) and "2024-12-01 16:20:34"; false when not a date
static bool parse_when(const std::string& s, int64_t& t, std::string& text) {
    int Y, M, D, h = 0, m = 0, sec = 0;
    if (s.size() < 10 || sscanf(s.c_str(), "%d%*1[-:]%d%*1[-:]%d%*1[ T]%d:%d:%d", &Y, &M, &D, &h, &m, &sec) < 3) return false;
    if (Y < 1900 || Y > 2200 || M < 1 || M > 12 || D < 1 || D > 31) return false;
    t = days_from_civil(Y, unsigned(M), unsigned(D)) * 86400 + h * 3600 + m * 60 + sec;
    char b[32];
    snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d:%02d", Y, M, D, h, m, sec);
    text = b;
    return true;
}
static void when_from_mtime(FileInfo& f) {
    tm lt{};
    platform::local_tm(f.mtime / 1000, lt);
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &lt);
    std::string text;
    parse_when(b, f.taken, f.taken_text);
    f.flags |= kNoDate;
}

static void from_exif(const TinyEXIF::EXIFInfo& e, FileInfo& f) {
    f.make = e.Make; f.model = e.Model; f.software = e.Software;
    f.lens = e.LensInfo.Model;
    if (!parse_when(e.DateTimeOriginal, f.taken, f.taken_text)) parse_when(e.DateTime, f.taken, f.taken_text);
    if (e.GeoLocation.hasLatLon() && (e.GeoLocation.Latitude != 0 || e.GeoLocation.Longitude != 0)) {
        f.has_gps = true; f.lat = e.GeoLocation.Latitude; f.lon = e.GeoLocation.Longitude;
    }
}

// Screens phones, tablets and computers take screenshots at (either way up)
static bool screen_sized(int w, int h) {
    static const int sizes[][2] = {{640, 1136}, {750, 1334}, {1080, 1920}, {1242, 2208}, {828, 1792}, {1125, 2436}, {1242, 2688}, {1170, 2532},
                                   {1284, 2778}, {1179, 2556}, {1290, 2796}, {1206, 2622}, {1320, 2868}, {1080, 2340}, {1080, 2400}, {1440, 3200},
                                   {1080, 2160}, {720, 1600}, {1440, 2560}, {1440, 3088}, {1080, 2412}, {720, 1280}, {1536, 2048}, {1620, 2160},
                                   {1668, 2224}, {1668, 2388}, {2048, 2732}, {1640, 2360}, {1488, 2266}, {768, 1366}, {1080, 1920}, {1440, 2560},
                                   {2160, 3840}, {900, 1440}, {1050, 1680}, {1800, 2880}, {1600, 2560}, {1964, 3024}, {2234, 3456}, {800, 1280},
                                   {1200, 1920}, {1080, 2460}, {1260, 2800}, {1344, 2992}};
    const int a = std::min(w, h), b = std::max(w, h);
    for (auto& s : sizes) if (a == s[0] && b == s[1]) return true;
    return false;
}
// sizes photos are commonly exported or resized to as well (1080 x 1920 ...): for those only a PNG counts as a screenshot
static bool common_photo_size(int w, int h) {
    const int a = std::min(w, h), b = std::max(w, h);
    return (a == 1080 && b == 1920) || (a == 720 && b == 1280) || (a == 1440 && b == 2560) || (a == 2160 && b == 3840) || (a == 1200 && b == 1920) ||
           (a == 800 && b == 1280) || (a == 768 && b == 1366) || (a == 900 && b == 1440) || (a == 1050 && b == 1680) || (a == 1600 && b == 2560);
}
static bool name_says_screenshot(const std::string& rel) {
    const std::string n = lower(rel);
    for (const char* k : {"screenshot", "screen shot", "screen_shot", "screencap", "\xe6\x88\xaa\xe5\xb1\x8f" /*截屏*/, "\xe6\x88\xaa\xe5\x9b\xbe" /*截图*/,
                          "\xe5\xb1\x8f\xe5\xb9\x95\xe6\x88\xaa\xe5\x9b\xbe" /*屏幕截图*/})
        if (n.find(k) != std::string::npos) return true;
    return false;
}

static void flags_and_category(FileInfo& f, const Features& ft, const std::string& head) {
    const bool camera = !f.make.empty() || !f.model.empty();
    if (f.kind == "photo") {
        // iOS marks its screenshots (XMP UserComment "Screenshot"); otherwise no camera and a screen's size, or the name
        const bool marked = head.find("Screenshot") != std::string::npos && !camera;
        const bool by_size = !camera && screen_sized(f.width, f.height) && (f.ext == "png" || !common_photo_size(f.width, f.height));
        if (marked || name_says_screenshot(f.rel) || by_size) f.flags |= kScreenshot;
        if (!camera && !(f.flags & kScreenshot)) f.flags |= kNoCamera;
        if (lower(f.lens).find("front") != std::string::npos) f.flags |= kSelfie;
    }
    if (!(f.flags & kScreenshot)) {
        if (ft.sharpness < kBlurryBelow) f.flags |= kBlurry;
        if (ft.brightness < kDarkMeanBelow && ft.dark_frac > 0.6) f.flags |= kDark;
        if (ft.bright_frac > kBrightFracOver) f.flags |= kOverexposed;
        if (std::max(f.width, f.height) > 0 && std::max(f.width, f.height) < kTinyLongBelow) f.flags |= kTiny;
    }
    if (f.kind == "video" && f.duration > 0 && f.duration < kShortVideoUnder) f.flags |= kShortVideo;
    f.category = category_of(f.flags, f.kind);
}

static bool write_thumb(Library& lib, const std::string& key, const Image& small, std::string& error) {
    const std::string path = lib.thumb_path(key);
    if (platform::exists(path)) return true;                         // the same content was seen before
    const std::string webp = encode_webp(resize_fit(small, kThumbLong), 72.f);
    const size_t cut = path.find_last_of(platform::separator());
    platform::make_dirs(path.substr(0, cut));
    // two copies of one picture analysed at once write the same thumbnail: the rename of the second can fail while the
    // first one lands; the thumbnail is there either way
    return platform::write_file_atomic(path, webp.data(), webp.size(), error) || platform::exists(path);
}

// ---------------------------------------------------------------------------------------------------------- videos
static void probe_video(FileInfo& f, const Tools& tools) {
    std::string out, err;
    if (!platform::run({tools.ffprobe, "-v", "error", "-print_format", "json", "-show_format", "-show_streams", f.path}, out, 30000, err)) throw std::runtime_error(err);
    Value v = Value::parse(out);
    const Value& fmt = v["format"];
    f.duration = std::atof(fmt["duration"].str("0").c_str());
    int rotation = 0;
    for (auto& s : v["streams"].items()) {
        if (s["codec_type"].str() != "video" || s["disposition"]["attached_pic"].integer() == 1) continue;
        f.width = int(s["width"].integer()); f.height = int(s["height"].integer());
        rotation = int(std::atof(s["tags"]["rotate"].str("0").c_str()));
        for (auto& sd : s["side_data_list"].items()) if (sd.has("rotation")) rotation = int(sd["rotation"].integer());
        break;
    }
    if (std::abs(rotation) % 180 == 90) std::swap(f.width, f.height);
    const Value& tags = fmt["tags"];
    f.make = tags["com.apple.quicktime.make"].str(tags["make"].str());
    f.model = tags["com.apple.quicktime.model"].str(tags["model"].str());
    f.software = tags["com.apple.quicktime.software"].str();
    // the local time with its offset (QuickTime), else the UTC time turned into this machine's local time
    if (!parse_when(tags["com.apple.quicktime.creationdate"].str(), f.taken, f.taken_text)) {
        int64_t t;
        std::string text;
        if (parse_when(tags["creation_time"].str(), t, text) && t > 0) {
            tm lt{};
            platform::local_tm(t, lt);
            char b[32];
            strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &lt);
            parse_when(b, f.taken, f.taken_text);
        }
    }
    // ISO 6709: "+37.6872-121.8681+102.920/"
    std::string loc = tags["com.apple.quicktime.location.ISO6709"].str(tags["location"].str());
    double la, lo;
    if (!loc.empty() && sscanf(loc.c_str(), "%lf%lf", &la, &lo) == 2 && (la != 0 || lo != 0)) { f.has_gps = true; f.lat = la; f.lon = lo; }
}

static bool poster(const std::string& path, double at, int long_side, const Tools& tools, Image& img, std::string& error) {
    std::string out;
    const std::string scale = "scale=w=" + std::to_string(long_side) + ":h=" + std::to_string(long_side) + ":force_original_aspect_ratio=decrease";
    char ss[32];
    snprintf(ss, sizeof ss, "%.3f", at);
    if (!platform::run({tools.ffmpeg, "-v", "error", "-ss", ss, "-i", path, "-frames:v", "1", "-vf", scale, "-f", "image2pipe", "-vcodec", "png", "-"}, out, 60000, error)) return false;
    if (out.empty()) { error = "ffmpeg gave no picture"; return false; }
    return decode_png(out, img, error);
}

bool video_frame(const std::string& path, double at, int long_side, const Tools& tools, Image& img, std::string& error) {
    return poster(path, at, long_side, tools, img, error);
}

static void analyze_video(FileInfo& f, Library& lib, const Tools& tools, bool reuse) {
    // a fingerprint, not the whole file: its size and 1 MB from its start, middle and end
    std::string all, part, err;
    for (uint64_t off : {uint64_t(0), f.size / 2, f.size > (1u << 20) ? f.size - (1u << 20) : 0}) {
        if (!platform::read_part(f.path, off, 1u << 20, part, err)) throw std::runtime_error(err);
        all += part;
    }
    all += std::to_string(f.size);
    f.hash = "v" + hex128(XXH3_128bits(all.data(), all.size()));
    f.thumb = f.hash;
    if (reuse && lib.reuse_analysis(f)) return;                           // scanned before (any folder): its analysis is taken
    if (tools.ffprobe.empty() || tools.ffmpeg.empty()) throw std::runtime_error("ffmpeg / ffprobe not found: videos are listed without their details");
    probe_video(f, tools);
    if (f.taken_text.empty()) when_from_mtime(f);
    Image img;
    if (!poster(f.path, std::min(1.0, f.duration / 3), kThumbLong, tools, img, err)) throw std::runtime_error(err);
    const Features ft = compute_features(img);
    f.phash = ft.phash; f.dhash = ft.dhash; f.sharpness = ft.sharpness; f.brightness = ft.brightness; f.dark_frac = ft.dark_frac; f.bright_frac = ft.bright_frac;
    flags_and_category(f, ft, "");
    if (!write_thumb(lib, f.thumb, img, err)) throw std::runtime_error("cannot write the thumbnail: " + err);
}

// ---------------------------------------------------------------------------------------------------------- photos
static void analyze_photo(FileInfo& f, Library& lib, const Tools& tools, bool reuse) {
    std::string bytes, err;
    if (!platform::read_file(f.path, bytes, err)) throw std::runtime_error(err);
    f.hash = hex128(XXH3_128bits(bytes.data(), bytes.size()));
    f.thumb = f.hash;
    if (reuse && lib.reuse_analysis(f)) return;                           // scanned before (any folder): its analysis is taken
    Decoded d;
    if (is_photo_ext(f.ext)) {
        if (!decode_small(f.ext, bytes, kThumbLong, d, err)) {
            std::string err2;                                    // CMYK JPEGs, 12-bit ones, odd files: ffmpeg may read them
            if (tools.ffmpeg.empty() || !poster(f.path, 0, kThumbLong, tools, d.img, err2)) throw std::runtime_error(err);
            d.full_w = d.img.w; d.full_h = d.img.h;
        }
    } else {
        // gif, bmp, tiff: through ffmpeg (its first frame)
        if (tools.ffmpeg.empty()) throw std::runtime_error("ffmpeg not found: " + f.ext + " pictures need it");
        if (!poster(f.path, 0, kThumbLong, tools, d.img, err)) throw std::runtime_error(err);
        d.full_w = d.img.w; d.full_h = d.img.h;
    }
    f.width = d.full_w; f.height = d.full_h;
    TinyEXIF::EXIFInfo e;
    e.clear();   // parseFromEXIFSegment (HEIC) starts from what is there: without this, a photo with no GPS got stray coordinates
    int r = TinyEXIF::PARSE_INVALID_JPEG;
    if (!d.exif.empty()) r = e.parseFromEXIFSegment(reinterpret_cast<const uint8_t*>(d.exif.data()), unsigned(d.exif.size()));
    else if (sniff_format(bytes) == "jpg") r = e.parseFrom(reinterpret_cast<const uint8_t*>(bytes.data()), unsigned(bytes.size()));
    if (r == TinyEXIF::PARSE_SUCCESS) from_exif(e, f);
    if (f.taken_text.empty()) when_from_mtime(f);
    const Features ft = compute_features(d.img);
    f.phash = ft.phash; f.dhash = ft.dhash; f.sharpness = ft.sharpness; f.brightness = ft.brightness; f.dark_frac = ft.dark_frac; f.bright_frac = ft.bright_frac;
    flags_and_category(f, ft, bytes.substr(0, 65536));
    if (!write_thumb(lib, f.thumb, d.img, err)) throw std::runtime_error("cannot write the thumbnail: " + err);
}

void analyze(FileInfo& f, Library& lib, const Tools& tools, bool reuse) {
    try {
        f.status = "ok";
        f.error.clear();
        if (f.kind == "video") analyze_video(f, lib, tools, reuse); else analyze_photo(f, lib, tools, reuse);
    } catch (const std::exception& e) {
        f.status = "error";
        f.error = e.what();
        if (f.category.empty()) f.category = f.kind;
        if (f.taken_text.empty()) when_from_mtime(f);
    }
}

bool make_preview(const std::string& path, const std::string& ext, const std::string& kind, const std::string& out_path, const Tools& tools,
                  std::string& error) {
    Image img;
    if (kind == "video" || is_other_still_ext(ext)) {
        if (tools.ffmpeg.empty()) { error = "ffmpeg not found"; return false; }
        if (!poster(path, kind == "video" ? 1.0 : 0.0, kPreviewLong, tools, img, error) &&
            !(kind == "video" && poster(path, 0, kPreviewLong, tools, img, error))) return false;
    } else {
        std::string bytes;
        if (!platform::read_file(path, bytes, error)) return false;
        Decoded d;
        if (!decode_small(ext, bytes, kPreviewLong, d, error)) return false;
        // a HEIC's thumbnail is too small for a preview: the whole picture then
        if (d.used_thumbnail && std::max(d.img.w, d.img.h) < kPreviewLong && !decode_full(ext, bytes, d, error)) return false;
        img = resize_fit(d.img, kPreviewLong);
    }
    const std::string webp = encode_webp(img, 82.f);
    platform::make_dirs(out_path.substr(0, out_path.find_last_of(platform::separator())));
    return platform::write_file_atomic(out_path, webp.data(), webp.size(), error);
}

}  // namespace kp
