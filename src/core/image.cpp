// image.cpp — decoders (libjpeg-turbo, libpng, libheif, libwebp), resizing and WebP output.
#include "core/image.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <png.h>
#include <turbojpeg.h>
#include <libheif/heif.h>
#include <webp/decode.h>
#include <webp/encode.h>
#include "TinyEXIF.h"
#include "platform/platform.hpp"

namespace kp {

bool is_photo_ext(const std::string& e) { return e == "jpg" || e == "jpeg" || e == "jpe" || e == "png" || e == "heic" || e == "heif" || e == "hif" || e == "avif" || e == "webp"; }
bool is_video_ext(const std::string& e) {
    for (const char* v : {"mov", "mp4", "m4v", "avi", "mkv", "3gp", "mts", "m2ts", "wmv", "webm", "mpg", "mpeg", "flv"}) if (e == v) return true;
    return false;
}
bool is_other_still_ext(const std::string& e) { return e == "gif" || e == "bmp" || e == "tif" || e == "tiff"; }

// ---------------------------------------------------------------------------------------------------------- resizing
// Each output pixel is the average of the source area it covers (exact coverage at the edges): sharp and free of
// aliasing when shrinking, which is all this program does.
Image resize_fit(const Image& src, int max_long) {
    if (src.empty()) return src;
    const int L = std::max(src.w, src.h);
    if (L <= max_long) return src;
    const double s = double(max_long) / L;
    Image dst;
    dst.w = std::max(1, int(src.w * s + 0.5));
    dst.h = std::max(1, int(src.h * s + 0.5));
    struct Tap { int i; float w; };
    auto taps = [](int in, int out) {
        std::vector<std::vector<Tap>> t{static_cast<size_t>(out)};
        const double scale = double(in) / out;
        for (int o = 0; o < out; o++) {
            const double a = o * scale, b = (o + 1) * scale;
            for (int i = int(a); i < std::min(in, int(std::ceil(b))); i++) {
                const double w = std::min(b, double(i + 1)) - std::max(a, double(i));
                if (w > 0) t[size_t(o)].push_back({i, float(w / scale)});
            }
        }
        return t;
    };
    const auto tx = taps(src.w, dst.w), ty = taps(src.h, dst.h);
    std::vector<float> row(size_t(dst.w) * 3);                    // one source row, shrunk across
    std::vector<float> acc(size_t(dst.w) * dst.h * 3, 0.f);
    for (int y = 0; y < src.h; y++) {
        const uint8_t* p = src.rgb.data() + size_t(y) * src.w * 3;
        for (int x = 0; x < dst.w; x++) {
            float r = 0, g = 0, b = 0;
            for (auto& t : tx[size_t(x)]) { const uint8_t* q = p + size_t(t.i) * 3; r += q[0] * t.w; g += q[1] * t.w; b += q[2] * t.w; }
            row[size_t(x) * 3] = r; row[size_t(x) * 3 + 1] = g; row[size_t(x) * 3 + 2] = b;
        }
        // which output rows this source row feeds
        const double scale = double(src.h) / dst.h;
        const int o0 = int(y / scale), o1 = std::min(dst.h - 1, int((y + 1) / scale));
        for (int o = o0; o <= o1; o++)
            for (auto& t : ty[size_t(o)]) {
                if (t.i != y) continue;
                float* a = acc.data() + size_t(o) * dst.w * 3;
                for (size_t k = 0; k < row.size(); k++) a[k] += row[k] * t.w;
            }
    }
    dst.rgb.resize(acc.size());
    for (size_t k = 0; k < acc.size(); k++) dst.rgb[k] = uint8_t(std::clamp(acc[k] + 0.5f, 0.f, 255.f));
    return dst;
}

// EXIF orientation: 1 as is, 2 mirrored, 3 turned 180, 4 flipped, 5 transposed, 6 turned 90 clockwise, 7 transversed,
// 8 turned 90 counter-clockwise
Image crop(const Image& src, int x, int y, int w, int h) {
    x = std::clamp(x, 0, src.w); y = std::clamp(y, 0, src.h);
    Image out;
    out.w = std::clamp(w, 0, src.w - x); out.h = std::clamp(h, 0, src.h - y);
    out.rgb.resize(size_t(out.w) * out.h * 3);
    for (int r = 0; r < out.h && out.w; r++) std::copy_n(&src.rgb[(size_t(y + r) * src.w + x) * 3], size_t(out.w) * 3, &out.rgb[size_t(r) * out.w * 3]);
    return out;
}

Image orient(const Image& src, int o) {
    if (o <= 1 || o > 8 || src.empty()) return src;
    const bool swap = o >= 5;
    Image d;
    d.w = swap ? src.h : src.w;
    d.h = swap ? src.w : src.h;
    d.rgb.resize(src.rgb.size());
    for (int y = 0; y < d.h; y++)
        for (int x = 0; x < d.w; x++) {
            int sx, sy;
            switch (o) {
                case 2: sx = src.w - 1 - x; sy = y; break;
                case 3: sx = src.w - 1 - x; sy = src.h - 1 - y; break;
                case 4: sx = x; sy = src.h - 1 - y; break;
                case 5: sx = y; sy = x; break;
                case 6: sx = y; sy = src.h - 1 - x; break;
                case 7: sx = src.w - 1 - y; sy = src.h - 1 - x; break;
                default: sx = src.w - 1 - y; sy = x; break;   // 8
            }
            std::memcpy(&d.rgb[(size_t(y) * d.w + x) * 3], &src.rgb[(size_t(sy) * src.w + sx) * 3], 3);
        }
    return d;
}

std::string encode_jpeg(const Image& img, int quality) {
    if (img.empty()) return "";
    tjhandle tj = tjInitCompress();
    if (!tj) return "";
    unsigned char* buf = nullptr;
    unsigned long size = 0;
    std::string out;
    if (tjCompress2(tj, img.rgb.data(), img.w, 0, img.h, TJPF_RGB, &buf, &size, TJSAMP_420, quality, TJFLAG_ACCURATEDCT) == 0)
        out.assign(reinterpret_cast<const char*>(buf), size);
    tjFree(buf);
    tjDestroy(tj);
    return out;
}

std::string encode_webp(const Image& img, float quality) {
    uint8_t* out = nullptr;
    const size_t n = WebPEncodeRGB(img.rgb.data(), img.w, img.h, img.w * 3, quality, &out);
    std::string s(reinterpret_cast<const char*>(out), n);
    WebPFree(out);
    return s;
}

// ---------------------------------------------------------------------------------------------------------- JPEG
static int jpeg_orientation(const std::string& bytes) {
    TinyEXIF::EXIFInfo e;
    return e.parseFrom(reinterpret_cast<const uint8_t*>(bytes.data()), unsigned(bytes.size())) == TinyEXIF::PARSE_SUCCESS ? e.Orientation : 1;
}

static bool decode_jpeg(const std::string& bytes, int min_long, Decoded& out, std::string& error) {
    // the TurboJPEG 3 API: unlike the old one it decodes JPEGs whose chroma subsampling it cannot name
    tjhandle tj = tj3Init(TJINIT_DECOMPRESS);
    if (!tj) { error = "turbojpeg"; return false; }
    std::unique_ptr<void, void (*)(tjhandle)> guard(tj, [](tjhandle h) { tj3Destroy(h); });
    auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    if (tj3DecompressHeader(tj, data, bytes.size()) != 0) { error = std::string("JPEG: ") + tj3GetErrorStr(tj); return false; }
    const int w = tj3Get(tj, TJPARAM_JPEGWIDTH), h = tj3Get(tj, TJPARAM_JPEGHEIGHT);
    tj3Set(tj, TJPARAM_FASTDCT, 1);
    // the smallest scale (1/8 ... 1) that still gives min_long on the long side
    int n = 0;
    tjscalingfactor* f = tj3GetScalingFactors(&n);
    tjscalingfactor best{1, 1};
    if (min_long > 0)
        for (int i = 0; i < n; i++) {
            const int cw = TJSCALED(w, f[i]), ch = TJSCALED(h, f[i]);
            if (std::max(cw, ch) >= min_long && int64_t(cw) * ch < int64_t(TJSCALED(w, best)) * TJSCALED(h, best)) best = f[i];
        }
    Image img;
    auto run = [&](tjscalingfactor sf) {
        if (tj3SetScalingFactor(tj, sf) != 0) return false;
        img.w = TJSCALED(w, sf); img.h = TJSCALED(h, sf);
        img.rgb.assign(size_t(img.w) * img.h * 3, 0);
        return tj3Decompress8(tj, data, bytes.size(), img.rgb.data(), 0, TJPF_RGB) == 0 || tj3GetErrorCode(tj) != TJERR_FATAL;
    };
    if (!run(best) && !(best.num != best.denom && run(tjscalingfactor{1, 1}))) { error = std::string("JPEG: ") + tj3GetErrorStr(tj); return false; }
    const int o = jpeg_orientation(bytes);
    out.img = orient(img, o);
    out.full_w = o >= 5 ? h : w;
    out.full_h = o >= 5 ? w : h;
    return true;
}

// ---------------------------------------------------------------------------------------------------------- PNG
bool decode_png(const std::string& bytes, Image& out, std::string& error) {
    png_image p;
    std::memset(&p, 0, sizeof p);
    p.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_memory(&p, bytes.data(), bytes.size())) { error = std::string("PNG: ") + p.message; return false; }
    p.format = PNG_FORMAT_RGB;
    out.w = int(p.width); out.h = int(p.height);
    out.rgb.resize(PNG_IMAGE_SIZE(p));
    png_color white{255, 255, 255};                                  // transparency over white
    if (!png_image_finish_read(&p, &white, out.rgb.data(), 0, nullptr)) { error = std::string("PNG: ") + p.message; png_image_free(&p); return false; }
    return true;
}

// ---------------------------------------------------------------------------------------------------------- HEIC, AVIF
struct HeifCtx { heif_context* c = heif_context_alloc(); ~HeifCtx() { heif_context_free(c); } };
struct HeifHandle { heif_image_handle* h = nullptr; ~HeifHandle() { if (h) heif_image_handle_release(h); } };
struct HeifImg { heif_image* i = nullptr; ~HeifImg() { if (i) heif_image_release(i); } };

static bool heif_to_image(heif_image_handle* h, Image& out, std::string& error) {
    HeifImg img;
    heif_error e = heif_decode_image(h, &img.i, heif_colorspace_RGB, heif_chroma_interleaved_RGB, nullptr);   // transformations applied
    if (e.code != heif_error_Ok) { error = std::string("HEIF: ") + e.message; return false; }
    int stride = 0;
    const uint8_t* p = heif_image_get_plane_readonly(img.i, heif_channel_interleaved, &stride);
    out.w = heif_image_get_width(img.i, heif_channel_interleaved);
    out.h = heif_image_get_height(img.i, heif_channel_interleaved);
    if (!p || out.w <= 0 || out.h <= 0) { error = "HEIF: no picture"; return false; }
    out.rgb.resize(size_t(out.w) * out.h * 3);
    for (int y = 0; y < out.h; y++) std::memcpy(&out.rgb[size_t(y) * out.w * 3], p + size_t(y) * stride, size_t(out.w) * 3);
    return true;
}

static bool decode_heif(const std::string& bytes, int min_long, Decoded& out, std::string& error) {
    HeifCtx ctx;
    heif_error e = heif_context_read_from_memory_without_copy(ctx.c, bytes.data(), bytes.size(), nullptr);
    if (e.code != heif_error_Ok) { error = std::string("HEIF: ") + e.message; return false; }
    HeifHandle main;
    e = heif_context_get_primary_image_handle(ctx.c, &main.h);
    if (e.code != heif_error_Ok) { error = std::string("HEIF: ") + e.message; return false; }
    out.full_w = heif_image_handle_get_width(main.h);
    out.full_h = heif_image_handle_get_height(main.h);
    // EXIF: the block starts with the offset of the TIFF header, as a 32-bit big-endian number
    heif_item_id meta[4];
    const int nm = heif_image_handle_get_list_of_metadata_block_IDs(main.h, "Exif", meta, 4);
    if (nm > 0) {
        const size_t sz = heif_image_handle_get_metadata_size(main.h, meta[0]);
        std::string blk(sz, '\0');
        if (sz > 4 && heif_image_handle_get_metadata(main.h, meta[0], blk.data()).code == heif_error_Ok) {
            const uint32_t off = (uint32_t(uint8_t(blk[0])) << 24) | (uint32_t(uint8_t(blk[1])) << 16) | (uint32_t(uint8_t(blk[2])) << 8) | uint8_t(blk[3]);
            if (4 + size_t(off) < sz) out.exif = std::string("Exif\0\0", 6) + blk.substr(4 + off);
        }
    }
    if (min_long > 0) {
        heif_item_id th[4];
        const int nt = heif_image_handle_get_list_of_thumbnail_IDs(main.h, th, 4);
        for (int i = 0; i < nt; i++) {
            HeifHandle t;
            if (heif_image_handle_get_thumbnail(main.h, th[i], &t.h).code != heif_error_Ok) continue;
            const int tl = std::max(heif_image_handle_get_width(t.h), heif_image_handle_get_height(t.h));
            // a thumbnail somewhat smaller than asked is still used: a full decode costs fifty times as much
            if (tl * 5 < min_long * 4) continue;
            std::string ignored;
            if (heif_to_image(t.h, out.img, ignored)) { out.used_thumbnail = true; return true; }
        }
    }
    return heif_to_image(main.h, out.img, error);
}

// libheif reads a file through this: from the disk in blocks, only the parts it asks for (the boxes, the EXIF item)
namespace {
struct PartReader {
    std::string path, block, error;
    uint64_t size = 0, pos = 0, block_at = 0;
    static PartReader& of(void* u) { return *static_cast<PartReader*>(u); }
    static int64_t get_position(void* u) { return int64_t(of(u).pos); }
    static int read(void* data, size_t n, void* u) {
        PartReader& r = of(u);
        auto* out = static_cast<char*>(data);
        while (n > 0) {
            if (r.pos < r.block_at || r.pos >= r.block_at + r.block.size()) {
                if (r.pos >= r.size) return 1;
                if (!platform::read_part(r.path, r.pos, std::max<size_t>(n, 256 * 1024), r.block, r.error) || r.block.empty()) return 1;
                r.block_at = r.pos;
            }
            const size_t k = std::min<size_t>(n, r.block_at + r.block.size() - r.pos);
            std::memcpy(out, r.block.data() + (r.pos - r.block_at), k);
            out += k; n -= k; r.pos += k;
        }
        return 0;
    }
    static int seek(int64_t p, void* u) { if (p < 0 || uint64_t(p) > of(u).size) return 1; of(u).pos = uint64_t(p); return 0; }
    static heif_reader_grow_status wait_for_file_size(int64_t target, void* u) {
        return uint64_t(target) > of(u).size ? heif_reader_grow_status_size_beyond_eof : heif_reader_grow_status_size_reached;
    }
};
}  // namespace

int heif_has_gps(const std::string& path, std::string& error) {
    PartReader r;
    r.path = path;
    int64_t mtime = 0;
    if (!platform::stat_file(path, r.size, mtime)) { error = "cannot read it"; return -1; }
    heif_reader api{};
    api.reader_api_version = 1;
    api.get_position = PartReader::get_position;
    api.read = PartReader::read;
    api.seek = PartReader::seek;
    api.wait_for_file_size = PartReader::wait_for_file_size;
    HeifCtx ctx;
    heif_error e = heif_context_read_from_reader(ctx.c, &api, &r, nullptr);
    if (e.code != heif_error_Ok) { error = std::string("HEIF: ") + (r.error.empty() ? e.message : r.error); return -1; }
    HeifHandle main;
    if ((e = heif_context_get_primary_image_handle(ctx.c, &main.h)).code != heif_error_Ok) { error = std::string("HEIF: ") + e.message; return -1; }
    heif_item_id meta[4];
    if (heif_image_handle_get_list_of_metadata_block_IDs(main.h, "Exif", meta, 4) < 1) return 0;
    const size_t sz = heif_image_handle_get_metadata_size(main.h, meta[0]);
    std::string blk(sz, '\0');
    if (sz <= 4 || heif_image_handle_get_metadata(main.h, meta[0], blk.data()).code != heif_error_Ok) { error = "HEIF: its EXIF cannot be read"; return -1; }
    const uint32_t off = (uint32_t(uint8_t(blk[0])) << 24) | (uint32_t(uint8_t(blk[1])) << 16) | (uint32_t(uint8_t(blk[2])) << 8) | uint8_t(blk[3]);
    if (4 + size_t(off) >= sz) return 0;
    const std::string exif = std::string("Exif\0\0", 6) + blk.substr(4 + off);
    TinyEXIF::EXIFInfo x;
    x.clear();
    if (x.parseFromEXIFSegment(reinterpret_cast<const uint8_t*>(exif.data()), unsigned(exif.size())) != TinyEXIF::PARSE_SUCCESS) return 0;
    return x.GeoLocation.hasLatLon() && (x.GeoLocation.Latitude != 0 || x.GeoLocation.Longitude != 0) ? 1 : 0;
}

std::string decoder_versions() {
    return std::string("libheif ") + heif_get_version() + ", webp " + std::to_string(WebPGetDecoderVersion());
}

// ---------------------------------------------------------------------------------------------------------- WebP
static bool decode_webp(const std::string& bytes, Decoded& out, std::string& error) {
    int w = 0, h = 0;
    uint8_t* p = WebPDecodeRGB(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), &w, &h);
    if (!p) { error = "WebP: cannot decode"; return false; }
    out.img.w = w; out.img.h = h;
    out.img.rgb.assign(p, p + size_t(w) * h * 3);
    WebPFree(p);
    out.full_w = w; out.full_h = h;
    return true;
}

// What the bytes say a file is, whatever its name: phones export HEIC pictures named .jpg, apps save PNGs as .jpg.
std::string sniff_format(const std::string& b) {
    auto at = [&](size_t i, const char* s) { return b.size() >= i + std::strlen(s) && b.compare(i, std::strlen(s), s) == 0; };
    if (b.size() >= 3 && uint8_t(b[0]) == 0xFF && uint8_t(b[1]) == 0xD8 && uint8_t(b[2]) == 0xFF) return "jpg";
    if (at(0, "\x89PNG")) return "png";
    if (at(0, "RIFF") && at(8, "WEBP")) return "webp";
    if (at(4, "ftyp")) {
        const std::string brand = b.size() >= 12 ? b.substr(8, 4) : "";
        if (brand == "avif" || brand == "avis") return "avif";
        if (brand == "heic" || brand == "heix" || brand == "heim" || brand == "heis" || brand == "hevc" || brand == "mif1" || brand == "msf1") return "heic";
        return "";                                               // an MP4 or QuickTime movie: not a still picture
    }
    if (at(0, "GIF8")) return "gif";
    if (at(0, "BM")) return "bmp";
    if (at(0, "II*") || at(0, "MM")) return "tiff";
    return "";
}

bool decode_small(const std::string& name_ext, const std::string& bytes, int min_long, Decoded& out, std::string& error) {
    const std::string sniffed = sniff_format(bytes);
    const std::string ext = sniffed.empty() ? name_ext : sniffed;
    if (ext == "jpg" || ext == "jpeg" || ext == "jpe") return decode_jpeg(bytes, min_long, out, error);
    if (ext == "heic" || ext == "heif" || ext == "hif" || ext == "avif") return decode_heif(bytes, min_long, out, error);
    if (ext == "png") { if (!decode_png(bytes, out.img, error)) return false; out.full_w = out.img.w; out.full_h = out.img.h; return true; }
    if (ext == "webp") return decode_webp(bytes, out, error);
    error = "not a format decoded here: " + ext;
    return false;
}
bool decode_full(const std::string& ext, const std::string& bytes, Decoded& out, std::string& error) { return decode_small(ext, bytes, 0, out, error); }

}  // namespace kp
