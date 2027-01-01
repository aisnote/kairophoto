// poster.cpp — see poster.hpp.
#include "core/poster.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <stdexcept>
#include "core/image.hpp"
#include "core/journey.hpp"
#include "core/lang.hpp"
#include "core/places.hpp"
#include "core/wishes.hpp"
#include "platform/platform.hpp"

namespace kp {
extern const char* kPosterNewyearHtml;
extern const char* kPosterFramesHtml;
extern const char* kCardHtml;
extern const char* kCardJs;
using json::Value;

namespace {
Value photo_of(Library& lib, int64_t id) {
    const Value f = lib.file(id);
    if (f.is_null()) throw std::runtime_error("no file " + std::to_string(id));
    if (f["status"].str() != "ok") throw std::runtime_error("file " + std::to_string(id) + " is " + f["status"].str());
    if (f["thumb"].str().empty()) throw std::runtime_error("file " + std::to_string(id) + " has no picture");
    return f;
}
// the large picture (1600 px, made from the pixels: no metadata), made now when it was never opened
std::string preview_of(Library& lib, const Value& f, const Tools& tools) {
    const std::string p = lib.preview_path(f["thumb"].str());
    std::string err;
    if (!platform::exists(p) && !make_preview(f["path"].str(), f["ext"].str(), f["kind"].str(), p, tools, err))
        throw std::runtime_error("the photo cannot be read: " + err);
    return p;
}
std::string fonts_dir(Library& lib) {
    const std::string p = find_places(lib.data());
    return p.empty() ? "" : p.substr(0, p.find_last_of("\\/")) + platform::native("/fonts");
}
bool has_people(const Value& f) {
    if (f["faces"].integer() > 0 || f["face_list"].size()) return true;
    for (auto& x : f["flags"].items()) if (x.str() == "people" || x.str() == "selfie") return true;
    return false;
}
// "上川町 · 日本", "Newport, United States": the town and the country (the state left out: short)
std::string short_place(const std::string& s, const std::string& sep) {
    const size_t a = s.find(sep), b = s.rfind(sep);
    return a == std::string::npos ? s : s.substr(0, a) + sep + s.substr(b + sep.size());
}
void replace_all(std::string& s, const std::string& from, const std::string& to) {
    for (size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) s.replace(p, from.size(), to);
}
void write(const std::string& path, const std::string& text) {
    std::string err;
    if (!platform::write_file_atomic(path, text.data(), text.size(), err)) throw std::runtime_error("cannot write " + path + ": " + err);
}
std::string kairoframe(const std::string& lang) {
    const std::string kf = find_kairoframe();
    if (kf.empty()) throw std::runtime_error(say(lang, "这台电脑还没有安装 KairoFrame（用它生成海报）：https://github.com/aisnote/kairoframe",
                                                 "KairoFrame is not installed on this computer: it draws the poster (https://github.com/aisnote/kairoframe)",
                                                 "このパソコンには KairoFrame がありません（ポスターの作成に使います）：https://github.com/aisnote/kairoframe"));
    return kf;
}
// the photo at the poster's size from the original; what only ffmpeg reads (a video, a TIFF): its large picture
std::filesystem::path path_of(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }
void write_photo(Library& lib, const Value& f, const Tools& tools, const std::string& path, int& pw, int& ph) {
    std::string bytes, err, photo;
    Decoded d;
    if (f["kind"].str() == "photo" && platform::read_file(f["path"].str(), bytes, err) && decode_small(f["ext"].str(), bytes, 3200, d, err))
        photo = encode_webp(resize_fit(d.img, 3200), 95.f);
    if (photo.empty() && !platform::read_file(preview_of(lib, f, tools), photo, err)) throw std::runtime_error("the photo cannot be read: " + err);
    write(path, photo);
    pw = d.img.w; ph = d.img.h;
}
// KairoFrame draws the page in dir; the picture is written as a JPEG. cut: what is left magenta below the poster is cut off
void draw(const std::string& kf, const std::string& dir, const std::string& out, bool cut) {
    std::string got, bytes, err;
    const std::string png = dir + platform::native("/poster.png");
    platform::remove_file(png);
    if (!platform::run({kf, "frame", dir, "--at", "0.5", "-o", png, "--json"}, got, 3 * 60 * 1000, err) || !platform::exists(png)) {
        try { const Value v = Value::parse(got); if (v["error"].has("message")) err += ": " + v["error"]["message"].str(); } catch (...) {}
        throw std::runtime_error("KairoFrame could not draw the poster: " + err);
    }
    Image drawn;
    if (!platform::read_file(png, bytes, err) || !decode_png(bytes, drawn, err)) throw std::runtime_error("the drawn poster cannot be read: " + err);
    if (cut) {
        auto empty = [&](int y) {
            for (int x : {0, drawn.w / 3, drawn.w / 2, drawn.w - 1}) {
                const uint8_t* p = &drawn.rgb[(size_t(y) * drawn.w + x) * 3];
                if (p[0] != 255 || p[1] != 0 || p[2] != 255) return false;
            }
            return true;
        };
        while (drawn.h > 0 && empty(drawn.h - 1)) drawn.h--;
        if (drawn.h < 100) throw std::runtime_error("the poster came out empty");
        drawn.rgb.resize(size_t(drawn.w) * drawn.h * 3);
    }
    const std::string jpeg = encode_jpeg(drawn, 95);
    if (jpeg.empty()) throw std::runtime_error("the poster could not be written as a JPEG");
    write(out, jpeg);
    platform::remove_file(png);
}
}  // namespace

Value prepare_poster(Library& lib, int64_t id, const Tools& tools) {
    const Value f = photo_of(lib, id);
    Value v = Value::object({{"id", id}, {"image", preview_of(lib, f, tools)}, {"taken", f["taken"].str()}, {"people", has_people(f)},
                             {"lines", photo_wishes(lib, id, "zh", true)["lines"]}, {"lines_en", photo_wishes(lib, id, "en", true)["lines"]}});
    for (const char* k : {"place", "place_en", "labels", "event"}) if (f.has(k)) v.set(k, f[k]);
    return v;
}

Value make_poster(Library& lib, int64_t id, const PosterOptions& o, const Tools& tools, std::string out) {
    const Value f = photo_of(lib, id);
    const std::string kf = kairoframe(o.lang);
    bool known = false;
    for (auto& t : kPosterTemplates) known = known || o.tmpl == t.id;
    if (!known) throw std::runtime_error("no template \"" + o.tmpl + "\"");
    const std::string name = "poster-" + std::to_string(id) + "-" + o.tmpl, posters = lib.data() + platform::native("/posters/"), dir = posters + name;
    const std::string assets = dir + platform::native("/assets/");
    if (!platform::make_dirs(dir + platform::native("/assets"))) throw std::runtime_error("cannot make the folder " + dir);
    if (out.empty()) out = posters + name + ".jpg";

    int pw = 0, ph = 0;
    write_photo(lib, f, tools, assets + "photo.webp", pw, ph);
    if (pw <= 0 || ph <= 0) { pw = int(f["width"].integer()); ph = int(f["height"].integer()); }
    if (pw <= 0 || ph <= 0) throw std::runtime_error("the photo's size is not known");

    std::tm now{};
    platform::local_tm(std::time(nullptr), now);
    const int year = o.year ? o.year : now.tm_year + 1900 + (now.tm_mon >= 6 ? 1 : 0);
    const bool en = o.lang == "en";
    const std::string caption = !o.caption.empty() ? o.caption : photo_wishes(lib, id, o.lang, o.place)["lines"].items().at(0).str();
    std::string meta;
    if (o.place) {
        meta = short_place(place_text(o.lang, f["place"].str(), f["place_en"].str()), en ? ", " : " · ");
        bool dated = f["taken"].str().size() >= 7;
        for (auto& x : f["flags"].items()) if (x.str() == "no_date") dated = false;
        if (dated) meta += (meta.empty() ? "" : " · ") + f["taken"].str().substr(0, 4) + "." + f["taken"].str().substr(5, 2);
    }
    // the faces, in parts of the photo: the figures are kept off them
    double x0 = 1, y0 = 1, x1 = 0, y1 = 0;
    for (auto& x : f["face_list"].items()) {
        const auto& b = x["box"].items();
        if (b.size() < 4) continue;
        x0 = std::min(x0, b[0].num()); y0 = std::min(y0, b[1].num());
        x1 = std::max(x1, b[0].num() + b[2].num()); y1 = std::max(y1, b[1].num() + b[3].num());
    }
    Value faces;
    if (x1 > x0) { faces = Value::array(); for (double v : {x0, y0, x1, y1}) faces.push(v); }
    const int W = 2160;
    int H = 2700;
    const bool window = o.tmpl == "window";
    Value box;
    if (!window) {
        // the frame round the photo, in units of a page 1080 wide: above it, beside it, and the words' room below. The photo
        // is shown whole: the page grows with it from square to 3:4, then the photo gets narrower
        double top = 64, side = 64, foot = 440;                             // night
        if (o.tmpl == "blank") { top = 60; side = 60; foot = 250; }
        else if (o.tmpl == "palette") { top = 56; side = 56; foot = 488; }
        else if (o.tmpl == "red") { top = 70; side = 70; foot = 384; }
        else if (o.tmpl == "polaroid") { top = 104; side = 96; foot = 380; }
        double w = 1080 - 2 * side, h = w * ph / pw, page = top + h + foot;
        if (page > 1440) { page = 1440; h = page - top - foot; w = h * pw / ph; }
        if (page < 1080) { top += (1080 - page) * 0.4; page = 1080; }
        H = int(std::lround(page)) * 2;
        box = Value::array();
        for (double v : {(1080 - w) / 2, top, w, h}) box.push(int64_t(std::lround(v * 2)));
    }
    const Value data = Value::object({{"width", W}, {"height", H}, {"template", o.tmpl}, {"box", box}, {"lang", en ? "en" : "zh"}, {"year", std::to_string(year)}, {"wish", "Happy New Year"},
                                      {"caption", caption}, {"meta", meta}, {"brand", o.brand ? "KairoPhoto" : ""}, {"photo", "assets/photo.webp"},
                                      {"faces", faces}, {"seed", id % 100000 + 7}});
    std::string html = window ? kPosterNewyearHtml : kPosterFramesHtml;
    replace_all(html, "{{W}}", std::to_string(W));
    replace_all(html, "{{H}}", std::to_string(H));
    replace_all(html, "{{LANG}}", html_lang(o.lang));
    replace_all(html, "新年快乐", say(o.lang, "新年快乐", "", "謹賀新年"));
    own_fonts(html, o.lang, fonts_dir(lib), dir);
    write(assets + "data.js", "window.KP_POSTER = " + data.dump() + ";\n");
    write(dir + platform::native("/index.html"), html);

    draw(kf, dir, out, false);
    return Value::object({{"id", id}, {"image", out}, {"template", o.tmpl}, {"caption", caption}, {"year", year}, {"place_shown", meta}, {"people", has_people(f)}});
}

std::vector<CardTemplate> card_templates() {
    // the lines  add("id", "category", "zh", "en", {...
    std::vector<CardTemplate> v;
    const std::string js = kCardJs, head = "\n  add(\"";
    for (size_t p = 0; (p = js.find(head, p)) != std::string::npos;) {
        p += head.size() - 1;
        std::string word[4];
        for (auto& w : word) {
            const size_t a = js.find('"', p), b = js.find('"', a + 1);
            if (a == std::string::npos || b == std::string::npos) return v;
            w = js.substr(a + 1, b - a - 1);
            p = b + 1;
        }
        v.push_back({word[0], word[1], word[2], word[3]});
    }
    return v;
}

Value card_info(Library& lib, int64_t id, const std::string& lang, bool place) {
    const Value f = photo_of(lib, id), w = photo_wishes(lib, id, lang, place, false);
    Value v = Value::object({{"id", id}, {"lang", lang_or_zh(lang)}, {"line", w["lines"].items().empty() ? "" : w["lines"].items()[0].str()}, {"lines", w["lines"]},
                             {"scenes", w["scenes"]}, {"show_place", place}, {"people", has_people(f)}});
    if (place) {
        if (f.has("place")) v.set("place", place_text(lang_or_zh(lang), f["place"].str(), f["place_en"].str()));
        if (f.has("place_en")) v.set("place_en", f["place_en"]);
        if (f.has("lat") && f.has("lon")) for (const char* k : {"lat", "lon"}) v.set(k, std::round(f[k].num() * 10) / 10);
        const std::string t = f["taken"].str();
        bool dated = t.size() >= 10;
        for (auto& x : f["flags"].items()) if (x.str() == "no_date") dated = false;
        if (dated) { v.set("date", t.substr(0, 10)); if (t.size() >= 16) v.set("time", t.substr(11, 5)); }
    }
    // "Canon EOS R5", "iPhone 15 Pro", "SONY ILCE-7M4": the maker only when the model does not say it
    const std::string make = f["make"].str(), model = f["model"].str(), first = make.substr(0, make.find(' '));
    if (!model.empty()) v.set("camera", first.empty() || first == "Apple" || model.compare(0, first.size(), first) == 0 ? model : first + " " + model);
    if (f.has("lens")) v.set("lens", f["lens"]);
    std::tm now{};
    platform::local_tm(std::time(nullptr), now);
    char day[32];
    std::snprintf(day, sizeof day, "%04d-%02d-%02d", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
    v.set("today", day);
    return v;
}

Value make_card(Library& lib, int64_t id, const CardOptions& o, const Tools& tools, std::string out) {
    namespace fs = std::filesystem;
    const Value f = photo_of(lib, id);
    const std::string kf = kairoframe(o.lang);
    bool known = o.tmpl == "auto";
    for (auto& t : card_templates()) known = known || o.tmpl == t.id;
    if (!known) throw std::runtime_error("no template \"" + o.tmpl + "\"");
    const std::string fonts = fonts_dir(lib);
    if (fonts.empty() || !platform::is_dir(fonts)) throw std::runtime_error("the fonts (models/fonts) are missing");
    const std::string posters = lib.data() + platform::native("/posters/"), name = "card-" + std::to_string(id) + "-" + o.tmpl, dir = posters + name;
    if (out.empty()) out = posters + name + ".jpg";
    if (!platform::make_dirs(dir + platform::native("/assets")) || !platform::make_dirs(dir + platform::native("/fonts"))) throw std::runtime_error("cannot make the folder " + dir);
    // the page's folder is taken away at the end, whatever happens
    struct Clean { fs::path p; ~Clean() { std::error_code e; fs::remove_all(p, e); } } clean{path_of(dir)};

    Value info = card_info(lib, id, o.lang, o.place);
    if (!o.caption.empty()) info.set("line", o.caption);
    int pw = 0, ph = 0;
    write_photo(lib, f, tools, dir + platform::native("/assets/photo.webp"), pw, ph);
    std::string thumb, err;
    if (!platform::read_file(lib.thumb_path(f["thumb"].str()), thumb, err)) throw std::runtime_error("the photo's small picture cannot be read: " + err);
    write(dir + platform::native("/assets/thumb.webp"), thumb);
    // the fonts: links where the disk allows it, else copies
    for (auto& e : fs::directory_iterator(path_of(fonts))) {
        if (e.path().extension() != ".woff2") continue;
        const std::u8string from = e.path().u8string(), file = e.path().filename().u8string();
        link_file(std::string(from.begin(), from.end()), dir + platform::native("/fonts/") + std::string(file.begin(), file.end()));
    }
    std::string html = kCardHtml;
    replace_all(html, "{{W}}", "2160");
    replace_all(html, "{{H}}", "3280");              // the tallest a template makes; the rest is cut off
    replace_all(html, "{{LANG}}", html_lang(o.lang));
    write(dir + platform::native("/lang.js"), lang_js());
    write(dir + platform::native("/assets/data.js"), "window.KP_CARD = " + Value::object({{"template", o.tmpl}, {"info", info}}).dump() + ";\n");
    write(dir + platform::native("/card.js"), kCardJs);
    write(dir + platform::native("/index.html"), html);
    draw(kf, dir, out, true);
    return Value::object({{"id", id}, {"image", out}, {"template", o.tmpl}, {"caption", info["line"]}, {"people", has_people(f)}});
}

}  // namespace kp
