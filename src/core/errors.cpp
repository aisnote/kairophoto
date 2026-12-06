// errors.cpp — where things went wrong: the program's own log (Library::log) and the report of `kairophoto errors`
// (Library::errors): files that cannot be read, files gone, the AI's and the face pass's failures, and the log, each
// grouped by cause with a plain explanation, what to do, and examples.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <map>
#include <regex>
#include "core/library.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;

namespace {
constexpr uint64_t kLogMax = 5u << 20;            // past this the log starts again; the older part is kairophoto.1.log

std::string now_text(int64_t ms) {
    std::tm t{};
    platform::local_tm(ms / 1000, t);
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &t);
    return b;
}
std::string one_line(std::string s) {
    for (auto& c : s) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    return s;
}
// A message without what differs from file to file (paths), so that the same cause groups together
std::string cause_of(const std::string& msg) {
    static const std::regex path(R"((?:[A-Za-z]:[\\/]|\\\\|/(?:home|mnt|media|Users|tmp|var|opt|usr)/)[^\s:'"]*)");
    const std::string m = one_line(msg);
    std::string s;
    size_t at = 0;
    for (std::sregex_iterator it(m.begin(), m.end(), path), end; it != end; ++it) {
        s += m.substr(at, size_t(it->position()) - at);
        // a program (ffmpeg.exe, ffprobe) keeps its name: it says which tool failed; a file's path does not
        const std::string p = it->str(), name = p.substr(p.find_last_of("\\/") + 1);
        std::string low = name;
        for (auto& c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
        const bool tool = (low.size() > 4 && low.compare(low.size() - 4, 4, ".exe") == 0) || low == "ffmpeg" || low == "ffprobe";
        s += tool ? name : "…";
        at = size_t(it->position() + it->length());
    }
    s += m.substr(at);
    if (s.size() > 160) s = s.substr(0, 157) + "...";
    return s;
}
// What a cause means and what to do about it, for the causes met in practice
struct Explained { const char* match; const char* explain; const char* todo; };
const Explained kExplained[] = {
    {"ffmpeg / ffprobe not found", "ffmpeg is missing, so videos (and gif, bmp, tiff) are listed without their details",
     "install it (get-ffmpeg.ps1, on Linux get-ffmpeg.sh), then: kairophoto scan <folder> --retry-errors"},
    {"ffmpeg not found", "ffmpeg is missing", "install it (get-ffmpeg.ps1, on Linux get-ffmpeg.sh), then scan with --retry-errors"},
    {"HEIF: Invalid input", "the HEIC decoder (libheif) refuses how this HEIC is put together; the picture itself is most likely fine",
     "look at it on the phone or in another viewer; a copy saved as JPEG would be read"},
    {"HEIF:", "the HEIC decoder could not read this file", "look at it in another viewer: damaged, or an unusual HEIC"},
    {"ffprobe", "ffprobe could not read this video", "play it: it may be damaged, cut short, or not a video at all"},
    {"ffmpeg gave no picture", "ffmpeg could open this video but got no picture from it", "play it: it may be damaged or have no video track"},
    {"ffmpeg", "ffmpeg could not read this video", "play it: it may be damaged, cut short, or in a format this ffmpeg lacks"},
    {"Not a JPEG file", "named as a JPEG but it is not one (another format, or damaged)", "look at it; rename it if it is another format"},
    {"JPEG:", "a damaged JPEG", "look at it; a copy may be fine elsewhere"},
    {"PNG", "a damaged PNG", "look at it"},
    {"WebP:", "a damaged WebP picture (or not a WebP although named so)", "look at it"},
    {"not a format decoded here", "the file is in another format than its name says (a BMP named .jpg, say)",
     "rename it to its real format; with ffmpeg installed, kairophoto scan <folder> --retry-errors may read it"},
    {"cannot decode the thumbnail", "its thumbnail is damaged", "kairophoto scan <folder> --force makes it again"},
    {"the original could not be read", "the face pass could not read the original", "look at the file; is the drive connected?"},
    {"no frame of the video", "no frame of the video could be read for faces", "play it: it may be damaged"},
    {"Access is denied", "Windows refused access to the file", "check its permissions, or whether another program has it open"},
    {"cannot read", "the file could not be read", "is the drive connected? is the file open elsewhere?"},
    {"not there any more", "the file was gone when it was needed", "it was moved or deleted by something else"},
    {"its bytes differ", "the catalogue took it for a copy, but its bytes differ from the one kept: it changed since it was scanned",
     "scan again to catch up; it was left where it was"},
    {"the same file on disk", "two paths to one file (a link), not a second copy", "nothing to do: it was left alone"},
};
const Explained* explain(const std::string& cause) {
    for (auto& e : kExplained) if (cause.find(e.match) != std::string::npos) return &e;
    return nullptr;
}
// groups by cause: {cause, count, explain?, todo?, examples[]} in decreasing count
struct Groups {
    std::map<std::string, std::pair<int64_t, std::vector<std::string>>> by;
    int examples;
    explicit Groups(int n) : examples(n) {}
    void add(const std::string& cause, const std::string& example) {
        auto& g = by[cause];
        g.first++;
        if (int(g.second.size()) < examples && !example.empty()) g.second.push_back(example);
    }
    Value json(const char* key = "cause") const {
        std::vector<const std::pair<const std::string, std::pair<int64_t, std::vector<std::string>>>*> v;
        for (auto& g : by) v.push_back(&g);
        std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->second.first != b->second.first ? a->second.first > b->second.first : a->first < b->first; });
        Value out = Value::array();
        for (auto* g : v) {
            Value o = Value::object({{key, g->first}, {"count", g->second.first}});
            if (std::string(key) == "cause")
                if (const Explained* e = explain(g->first)) { o.set("explain", e->explain); o.set("todo", e->todo); }
            Value ex = Value::array();
            for (auto& x : g->second.second) ex.push(x);
            o.set("examples", ex);
            out.push(o);
        }
        return out;
    }
};
std::string parent_folder(const std::string& rel, int levels) {
    // the first `levels` folders of a path below its root: where a group of missing files was
    std::string out;
    int n = 0;
    size_t p = 0;
    while (n < levels) {
        const size_t q = rel.find_first_of("\\/", p);
        if (q == std::string::npos) break;
        out = rel.substr(0, q);
        p = q + 1;
        n++;
    }
    return out.empty() ? "." : out;
}
}  // namespace

std::string Library::log_path() const { return data_ + platform::native("/logs/kairophoto.log"); }

void Library::log(const std::string& step, const std::string& where, const std::string& what) {
    try {
        std::lock_guard<std::mutex> l(log_mu_);
        const std::string path = log_path();
        uint64_t size = 0;
        int64_t mt = 0;
        if (platform::stat_file(path, size, mt) && size > kLogMax) {
            const std::string old = data_ + platform::native("/logs/kairophoto.1.log");
            platform::remove_file(old);
            std::string err;
            platform::move_file(path, old, err);
        }
        platform::make_dirs(data_ + platform::native("/logs"));
        const std::string line = now_text(platform::now_ms()) + "\t" + one_line(step) + "\t" + one_line(where) + "\t" + one_line(what) + "\n";
        if (FILE* f = platform::open_append(path)) { std::fwrite(line.data(), 1, line.size(), f); std::fclose(f); }
    } catch (...) {}
}

int64_t Library::forget_appledouble() {
    std::vector<int64_t> gone;
    std::lock_guard<std::mutex> l(mu_);
    {
        auto s = db_->prepare("SELECT id, path FROM files WHERE path LIKE '%._%'");
        while (s.step()) {
            const std::string p = s.text(1);
            const size_t slash = p.find_last_of("\\/");
            if (p.compare(slash == std::string::npos ? 0 : slash + 1, 2, "._") == 0) gone.push_back(s.i64(0));
        }
    }
    if (gone.empty()) return 0;
    Transaction t(*db_);
    auto f = db_->prepare("DELETE FROM faces WHERE file_id=?");
    auto d = db_->prepare("DELETE FROM files WHERE id=?");
    for (auto id : gone) { f.bind(1, id); f.run(); d.bind(1, id); d.run(); }
    t.commit();
    emb_gen_++;
    return int64_t(gone.size());
}

std::vector<std::pair<int64_t, std::string>> Library::heic_with_gps() {
    std::vector<std::pair<int64_t, std::string>> out;
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare("SELECT id, path FROM files WHERE lat IS NOT NULL AND status='ok' AND lower(ext) IN ('heic','heif')");
    while (s.step()) out.push_back({s.i64(0), s.text(1)});
    return out;
}

int64_t Library::clear_gps(const std::vector<int64_t>& ids) {
    if (ids.empty()) return 0;
    std::lock_guard<std::mutex> l(mu_);
    Transaction t(*db_);
    auto u = db_->prepare("UPDATE files SET lat=NULL, lon=NULL, place=NULL, place_en=NULL, country=NULL WHERE id=?");
    for (auto id : ids) { u.bind(1, id); u.run(); }
    t.commit();
    return int64_t(ids.size());
}

Value Library::errors(int64_t since_ms, int examples) {
    Value out = Value::object();
    std::map<int64_t, std::string> path_of;          // "#id" in the log: its path
    {
        std::lock_guard<std::mutex> l(mu_);
        // 1. files that cannot be read (the scan's analysis failed)
        Groups un(examples);
        int64_t n = 0;
        auto s = db_->prepare("SELECT path, error, kind FROM files WHERE status='error' ORDER BY path");
        while (s.step()) { n++; un.add(cause_of(s.text(1)) + (s.text(2) == "video" ? " [video]" : " [photo]"), s.text(0)); }
        out.set("unreadable", Value::object({{"count", n}, {"groups", un.json()}}));
        // 2. files gone: by the folder they were in
        Groups gone(examples);
        n = 0;
        auto m = db_->prepare("SELECT rel, path FROM files WHERE status='missing' ORDER BY rel");
        while (m.step()) { n++; gone.add(parent_folder(m.text(0), 3), m.text(1)); }
        out.set("missing", Value::object({{"count", n}, {"groups", gone.json("folder")},
                                          {"explain", "files the catalogue knew that the last scan did not find: moved or deleted by something else, or their drive was not connected"}}));
        // 3. the AI and the face pass
        Groups ai(examples);
        n = 0;
        auto a = db_->prepare("SELECT path, ai_error FROM files WHERE status='ok' AND ai_error IS NOT NULL AND ai_error<>'' ORDER BY path");
        while (a.step()) { n++; ai.add(cause_of(a.text(1)), a.text(0)); }
        out.set("ai", Value::object({{"count", n}, {"groups", ai.json()}}));
        // paths for the log's "#id"
        std::string text, err;
        if (platform::read_file(log_path(), text, err)) {
            std::regex id(R"(\t#(\d+)\t)");
            for (std::sregex_iterator it(text.begin(), text.end(), id), end; it != end; ++it) path_of[std::atoll((*it)[1].str().c_str())];
            auto p = db_->prepare("SELECT path FROM files WHERE id=?");
            for (auto& [i, path] : path_of) { p.bind(1, i); if (p.step()) path = p.text(0); p.reset(); }
        }
    }
    // 4. the log: the older file first, then the current one; lines since since_ms
    Groups steps(examples);
    Value recent = Value::array();
    std::vector<Value> last;
    int64_t n = 0;
    const std::string since = since_ms > 0 ? now_text(since_ms) : "";
    for (const std::string& file : {data_ + platform::native("/logs/kairophoto.1.log"), log_path()}) {
        std::string text, err;
        if (!platform::read_file(file, text, err)) continue;
        size_t p = 0;
        while (p < text.size()) {
            size_t e = text.find('\n', p);
            if (e == std::string::npos) e = text.size();
            const std::string line = text.substr(p, e - p);
            p = e + 1;
            const size_t t1 = line.find('\t'), t2 = line.find('\t', t1 + 1), t3 = line.find('\t', t2 + 1);
            if (t1 == std::string::npos || t2 == std::string::npos || t3 == std::string::npos) continue;
            const std::string when = line.substr(0, t1), step = line.substr(t1 + 1, t2 - t1 - 1);
            std::string where = line.substr(t2 + 1, t3 - t2 - 1);
            const std::string what = line.substr(t3 + 1);
            if (!since.empty() && when < since) continue;
            if (where.size() > 1 && where[0] == '#') {
                auto it = path_of.find(std::atoll(where.c_str() + 1));
                if (it != path_of.end() && !it->second.empty()) where = it->second;
            }
            n++;
            steps.add(step + ": " + cause_of(what), where);
            last.push_back(Value::object({{"time", when}, {"step", step}, {"where", where}, {"what", what}}));
            if (last.size() > 20) last.erase(last.begin());
        }
    }
    for (auto& v : last) recent.push(v);
    Value lg = Value::object({{"file", log_path()}, {"since", since}, {"count", n}, {"groups", steps.json()}, {"recent", recent}});
    out.set("log", lg);
    return out;
}

}  // namespace kp
