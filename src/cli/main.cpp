// kairophoto — scan photo and video folders into a catalogue (SQLite + WebP thumbnails), find duplicates, screenshots,
// selfies and poor pictures, browse them on a local web page, and move what is not wanted to a trash folder.
// Every command takes --json and then prints one JSON document on stdout (for scripts and coding agents).
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <chrono>
#include <thread>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "ai/net.hpp"
#include "core/ai_pass.hpp"
#include "core/analyze.hpp"
#include "core/journey.hpp"
#include "core/library.hpp"
#include "core/lang.hpp"
#include "core/poster.hpp"
#include "core/places.hpp"
#include "core/scan.hpp"
#include "platform/platform.hpp"
#include "web/server.hpp"

using namespace kp;
using json::Value;

namespace {

struct Usage : std::runtime_error { using std::runtime_error::runtime_error; };

struct Args {
    std::vector<std::string> pos;
    std::map<std::string, std::string> opt;
    bool has(const std::string& k) const { return opt.count(k) > 0; }
    std::string get(const std::string& k, const std::string& d = "") const { auto i = opt.find(k); return i == opt.end() ? d : i->second; }
    int64_t num(const std::string& k, int64_t d) const {
        auto i = opt.find(k);
        if (i == opt.end()) return d;
        char* end = nullptr;
        const long long v = std::strtoll(i->second.c_str(), &end, 10);
        if (end == i->second.c_str() || *end) throw Usage("--" + k + " needs a whole number, got \"" + i->second + "\"");
        return v;
    }
};
Args parse(int argc, char** argv, const std::set<std::string>& values, const std::set<std::string>& flags) {
    Args a;
    for (int i = 2; i < argc; i++) {
        std::string s = argv[i];
        if (s.size() > 2 && s.compare(0, 2, "--") == 0) {
            std::string k = s.substr(2), v;
            const size_t eq = k.find('=');
            if (eq != std::string::npos) { v = k.substr(eq + 1); k = k.substr(0, eq); }
            if (flags.count(k) || k == "json") { a.opt[k] = "1"; continue; }
            if (!values.count(k) && k != "data") throw Usage("unknown option --" + k);
            if (eq == std::string::npos) { if (i + 1 >= argc) throw Usage("--" + k + " needs a value"); v = argv[++i]; }
            a.opt[k] = v;
        } else a.pos.push_back(s);
    }
    return a;
}

bool g_json = false;
void emit(const Value& v, const std::string& text) {
    if (g_json) std::printf("%s\n", v.dump(2).c_str()); else std::printf("%s", text.c_str());
    std::fflush(stdout);
}
std::string gb(int64_t b) { char s[32]; if (b >= 1000000000) snprintf(s, sizeof s, "%.2f GB", b / 1e9); else snprintf(s, sizeof s, "%.1f MB", b / 1e6); return s; }
Library open_library(const Args& a) { return Library(a.has("data") ? a.get("data") : platform::data_dir()); }
std::vector<int64_t> ids_from(const std::vector<std::string>& pos, size_t from) {
    std::vector<int64_t> ids;
    for (size_t i = from; i < pos.size(); i++) {
        char* end = nullptr;
        const long long v = std::strtoll(pos[i].c_str(), &end, 10);
        if (end == pos[i].c_str() || *end) throw Usage("not a file id: " + pos[i]);
        ids.push_back(v);
    }
    return ids;
}

std::atomic<bool> g_stop{false};

Value ai_json(const AiReport& r) {
    Value v = Value::object({{"available", r.available}, {"todo", r.todo}, {"done", r.done}, {"errors", r.errors}, {"seconds", r.seconds},
                             {"load_seconds", r.load_seconds}, {"stopped", r.stopped}, {"device", r.device}, {"models", r.models}, {"runtime", r.runtime}});
    if (!r.why_not.empty()) v.set("why_not", r.why_not);
    if (!r.fallback.empty()) v.set("fallback", r.fallback);
    if (r.faces_available) v.set("people", Value::object({{"photos", r.face_photos}, {"faces", r.faces}, {"persons", r.persons}, {"seconds", r.face_seconds}}));
    return v;
}
std::string ai_text(const AiReport& r) {
    char b[300];
    if (!r.available) { snprintf(b, sizeof b, "AI: not used (%s)\n", r.why_not.c_str()); return b; }
    std::string people;
    if (r.face_photos) {
        char p[160];
        snprintf(p, sizeof p, "faces: %lld in %lld photos and videos (%.1f s); %lld persons in two pictures or more\n", (long long)r.faces, (long long)r.face_photos,
                 r.face_seconds, (long long)r.persons);
        people = p;
    }
    if (!r.todo) return "AI: nothing new to look at\n" + people;
    snprintf(b, sizeof b, "AI (%s): %lld of %lld looked at in %.1f s (%.1f a second), %lld errors%s\n", r.device.c_str(), (long long)r.done, (long long)r.todo, r.seconds,
             r.seconds > 0 ? r.done / r.seconds : 0.0, (long long)r.errors, r.stopped ? "; stopped, run `kairophoto ai` to go on" : "");
    const std::string fell = r.fallback.empty() ? "" : "NVIDIA graphics (CUDA) not usable, the CPU was used: " + r.fallback + "\n";
    return fell + b + people;
}

// ---------------------------------------------------------------------------------------------------------- commands
int cmd_scan(int argc, char** argv) {
    Args a = parse(argc, argv, {"threads"}, {"force", "quiet", "no-ai", "retry-errors"});
    if (a.pos.empty()) throw Usage("which folders? kairophoto scan <folder> [<folder>...]");
    Library lib = open_library(a);
    ScanOptions o;
    o.roots = a.pos;
    o.threads = int(a.num("threads", 0));
    o.force = a.has("force");
    o.retry_errors = a.has("retry-errors");
    o.stop = &g_stop;
    platform::on_interrupt([] { g_stop = true; std::fprintf(stderr, "\nstopping: what is done is kept; scan again to go on\n"); });
    const bool quiet = a.has("quiet");
    ScanReport r = scan(lib, o, [&](const ScanProgress& p) {
        if (quiet) return;
        if (p.walking) std::fprintf(stderr, "\rlisting: %lld files (%lld unchanged)   ", (long long)p.listed, (long long)p.unchanged);
        else std::fprintf(stderr, "\ranalysing: %lld / %lld (%.0f a second), %lld errors   ", (long long)p.done, (long long)p.todo,
                          p.seconds > 0 ? p.done / std::max(0.001, p.seconds) : 0.0, (long long)p.errors);
    });
    if (!quiet) std::fprintf(stderr, "\n");
    Value v = Value::object({{"ok", !r.stopped}, {"stopped", r.stopped}, {"listed", r.listed}, {"unchanged", r.unchanged}, {"analysed", r.analysed},
                             {"photos", r.photos}, {"videos", r.videos}, {"errors", r.errors}, {"missing", r.missing}, {"groups", r.groups},
                             {"seconds", r.seconds}, {"listing_seconds", r.walk_seconds}, {"catalogue", lib.data()}, {"reused", r.reused}, {"appledouble", r.appledouble},
                             {"retried", r.retried}, {"gps_cleared", r.gps_cleared}});
    Value errs = Value::array();
    for (auto& e : r.error_samples) errs.push(Value::object({{"path", e.first}, {"error", e.second}}));
    v.set("error_samples", errs);
    Value sk = Value::array();
    for (auto& d : r.skipped_dirs) sk.push(d);
    v.set("skipped_thumbnail_folders", sk);
    v.set("forgotten", r.forgotten);
    char t[512];
    snprintf(t, sizeof t, "%s %lld files in %.1f s: %lld analysed (%lld photos, %lld videos), %lld unchanged, %lld errors, %lld gone; %d duplicate groups\n",
             r.stopped ? "stopped after" : "scanned", (long long)r.listed, r.seconds, (long long)r.analysed, (long long)r.photos, (long long)r.videos,
             (long long)r.unchanged, (long long)r.errors, (long long)r.missing, r.groups);
    std::string text = t;
    if (r.appledouble) text += "  " + std::to_string(r.appledouble) + " macOS \"._\" companion files left out (not pictures)\n";
    if (r.reused) text += "  " + std::to_string(r.reused) + " of them already in the catalogue (the same content elsewhere): its analysis taken, nothing decoded\n";
    if (r.retried) text += "  " + std::to_string(r.retried) + " files that could not be read were tried again\n";
    if (r.gps_cleared) text += "  " + std::to_string(r.gps_cleared) + " HEIC photos had wrong coordinates from an older version (they have none): taken off, with the place\n";
    for (auto& d : r.skipped_dirs) text += "  skipped (Lomorage's thumbnails, not photos): " + d + "\n";
    if (r.forgotten) text += "  " + std::to_string(r.forgotten) + " files of those folders taken out of the catalogue\n";
    for (size_t i = 0; i < r.error_samples.size() && i < 5; i++) text += "  error: " + r.error_samples[i].first + ": " + r.error_samples[i].second + "\n";
    if (!find_tools().ffmpeg.size()) text += "  note: ffmpeg not found (next to kairophoto, in its ffmpeg folder or on PATH): videos are listed without details\n";
    // the second look (faces, what the pictures show, search): from the thumbnails, resumable
    if (!r.stopped && !a.has("no-ai")) {
        AiOptions ao;
        ao.threads = o.threads;
        ao.stop = &g_stop;
        AiReport ar = ai_pass(lib, ao, [&](const AiProgress& p) {
            if (!quiet) std::fprintf(stderr, "\r%s: %lld / %lld (%.1f a second)   ", p.faces ? "faces (AI)  " : "looking (AI)", (long long)p.done, (long long)p.todo, p.seconds > 0 ? p.done / p.seconds : 0.0);
        });
        if (!quiet && (ar.todo || ar.face_photos)) std::fprintf(stderr, "\n");
        v.set("ai", ai_json(ar));
        text += ai_text(ar);
        if (ar.stopped) v.set("ok", false);
    }
    emit(v, text);
    return r.stopped ? 1 : 0;
}

int cmd_ai(int argc, char** argv) {
    Args a = parse(argc, argv, {"threads", "device"}, {"quiet"});
    Library lib = open_library(a);
    AiOptions ao;
    ao.threads = int(a.num("threads", 0));
    ao.device = a.get("device");
    ao.stop = &g_stop;
    platform::on_interrupt([] { g_stop = true; std::fprintf(stderr, "\nstopping: what is done is kept; run it again to go on\n"); });
    const bool quiet = a.has("quiet");
    AiReport r = ai_pass(lib, ao, [&](const AiProgress& p) {
        if (!quiet) std::fprintf(stderr, "\r%s: %lld / %lld (%.1f a second)   ", p.faces ? "faces" : "looking (AI)", (long long)p.done, (long long)p.todo, p.seconds > 0 ? p.done / p.seconds : 0.0);
    });
    if (!quiet && (r.todo || r.face_photos)) std::fprintf(stderr, "\n");
    if (!r.available) throw std::runtime_error("no AI: " + r.why_not);
    emit(ai_json(r), ai_text(r));
    return r.stopped ? 1 : 0;
}

int cmd_search(int argc, char** argv) {
    Args a = parse(argc, argv, {"limit", "category", "kind", "flag", "from", "to"}, {});
    if (a.pos.empty()) throw Usage("what to look for? kairophoto search \"海边的日落\"");
    std::string text;
    for (auto& p : a.pos) text += (text.empty() ? "" : " ") + p;
    Library lib = open_library(a);
    AiReport st = ai_status(lib);
    if (!st.available) throw std::runtime_error("no AI: " + st.why_not);
    Value f = Value::object();
    for (const char* k : {"category", "kind", "flag", "from", "to"}) if (a.has(k)) f.set(k, a.get(k));
    Value r = lib.search(text_embedding(lib, text), f, int(a.num("limit", 30)));
    r.set("text", text);
    std::string t;
    for (auto& x : r["files"].items()) {
        char line[96];
        snprintf(line, sizeof line, "%8lld  %.3f  %-19s  ", (long long)x["id"].integer(), x["score"].num(), x["taken"].str().c_str());
        t += line + x["path"].str() + "\n";
    }
    t += std::to_string(r["files"].size()) + " best of " + std::to_string(r["searched"].integer()) + " pictures for \"" + text + "\"\n";
    emit(r, t);
    return 0;
}

int cmd_status(int argc, char** argv) {
    Args a = parse(argc, argv, {}, {});
    Library lib = open_library(a);
    Value s = lib.stats();
    std::string t = "catalogue: " + lib.data() + "\n";
    t += "files: " + std::to_string(s["all"]["count"].integer()) + " (" + gb(s["all"]["bytes"].integer()) + "): " + std::to_string(s["photos"]["count"].integer()) +
         " photos, " + std::to_string(s["videos"]["count"].integer()) + " videos\n";
    t += "suggested for deletion: " + std::to_string(s["suggest_delete"]["count"].integer()) + " (" + gb(s["suggest_delete"]["bytes"].integer()) + ")\n";
    t += "groups: ";
    for (auto& g : s["groups"].members()) t += g.first + " " + std::to_string(g.second.integer()) + "  ";
    t += "\ncategories: ";
    for (auto& c : s["categories"].members()) t += c.first + " " + std::to_string(c.second.integer()) + "  ";
    t += "\nflags: ";
    for (auto& c : s["flags"].members()) t += c.first + " " + std::to_string(c.second.integer()) + "  ";
    t += "\npersons " + std::to_string(s["persons"].integer()) + ", events " + std::to_string(s["events"].integer()) + ", places " +
         std::to_string(s["places"].integer());
    t += "\nerrors " + std::to_string(s["errors"]["count"].integer()) + ", gone " + std::to_string(s["missing"]["count"].integer()) + ", in the trash " +
         std::to_string(s["trashed"]["count"].integer()) + "\n";
    {
        AiReport ar = ai_status(lib);
        const int64_t done = lib.ai_done();
        s.set("ai", Value::object({{"available", ar.available}, {"looked_at", done}, {"device", ar.device}}));
        t += "AI: " + (ar.available ? std::to_string(done) + " of " + std::to_string(s["all"]["count"].integer()) + " looked at (" + ar.device + ")" : "not used (" + ar.why_not + ")") + "\n";
    }
    t += "trash folder: " + (s["trash_dir"].str().empty() ? std::string("(not set: kairophoto config trash <folder>)") : s["trash_dir"].str()) + "\nroots:";
    for (auto& r : s["roots"].items()) t += " " + r.str();
    emit(s, t + "\n");
    return 0;
}

int cmd_query(int argc, char** argv) {
    Args a = parse(argc, argv, {"category", "kind", "flag", "group", "event", "person", "place", "country", "q", "from", "to", "sort", "limit", "offset", "status"},
                   {"suggest", "grouped"});
    Library lib = open_library(a);
    Value f = Value::object();
    for (const char* k : {"category", "kind", "flag", "place", "country", "q", "from", "to", "sort", "status"}) if (a.has(k)) f.set(k, a.get(k));
    for (const char* k : {"group", "event", "person", "limit", "offset"}) if (a.has(k)) f.set(k, a.num(k, 0));
    if (a.has("suggest")) f.set("suggest", true);
    if (a.has("grouped")) f.set("grouped", true);
    Value r = lib.query(f);
    std::string t;
    for (auto& x : r["files"].items()) {
        std::string flags;
        for (auto& fl : x["flags"].items()) flags += (flags.empty() ? "" : ",") + fl.str();
        char line[160];
        snprintf(line, sizeof line, "%8lld  %-19s  %-10s  %9s  ", (long long)x["id"].integer(), x["taken"].str().c_str(), x["category"].str().c_str(), gb(x["size"].integer()).c_str());
        t += line + x["path"].str() + (flags.empty() ? "" : "  [" + flags + "]") + (x["reason"].str().empty() ? "" : "  suggest delete: " + x["reason"].str()) + "\n";
    }
    t += std::to_string(r["files"].size()) + " of " + std::to_string(r["total"].integer()) + " (" + gb(r["bytes"].integer()) + ")\n";
    emit(r, t);
    return 0;
}

int cmd_dupes(int argc, char** argv) {
    Args a = parse(argc, argv, {"kind", "limit", "offset"}, {});
    Library lib = open_library(a);
    Value g = lib.groups(a.get("kind"), int(a.num("limit", 50)), int(a.num("offset", 0)));
    std::string t;
    for (auto& x : g["list"].items()) {
        t += "group " + std::to_string(x["group"].integer()) + " (" + x["kind"].str() + ", " + std::to_string(x["count"].integer()) + "):\n";
        Value files = lib.query(Value::object({{"group", x["group"].integer()}, {"sort", "group"}}))["files"];
        for (auto& f : files.items())
            t += std::string(f["best"].boolean() ? "  keep    " : "  delete? ") + std::to_string(f["id"].integer()) + "  " + f["path"].str() + "\n";
    }
    t += std::to_string(g["groups"].integer()) + " groups; deleting the suggested ones frees " + gb(g["bytes_to_free"].integer()) + "\n";
    emit(g, t);
    return 0;
}

int cmd_events(int argc, char** argv) {
    Args a = parse(argc, argv, {"limit", "offset", "min"}, {});
    Library lib = open_library(a);
    Value e = lib.events(int(a.num("limit", 50)), int(a.num("offset", 0)), int(a.num("min", 3)));
    std::string t;
    for (auto& x : e["list"].items()) {
        char line[200];
        snprintf(line, sizeof line, "%8lld  %s .. %s  %4lld photos %3lld videos  ", (long long)x["event"].integer(), x["start"].str().c_str(),
                 x["end"].str().substr(x["start"].str().substr(0, 10) == x["end"].str().substr(0, 10) ? 11 : 0).c_str(),
                 (long long)x["photos"].integer(), (long long)x["videos"].integer());
        std::string places;
        for (auto& p : x["places"].items()) places += (places.empty() ? "" : ", ") + p.str();
        t += line + places + "\n";
    }
    t += std::to_string(e["events"].integer()) + " events of " + std::to_string(a.num("min", 3)) + " files or more; "
         "kairophoto query --event ID --sort oldest lists one\n";
    emit(e, t);
    return 0;
}

// the journey film: the stops of the last years; with --video, rendered by KairoFrame
int cmd_journey(int argc, char** argv) {
    Args a = parse(argc, argv, {"years", "months", "from", "to", "min", "max", "lang", "size", "seconds", "project", "video", "music", "photo-seconds", "ending", "ending-style", "ending-template", "opening", "closing", "stops"},
                   {"endings", "all", "show-home", "with-people", "no-photos", "no-brand", "no-sounds"});
    Library lib = open_library(a);
    if (a.get("music") == "list") {                    // the music that comes with kairophoto
        const Value list = journey_music(lib);
        std::string t;
        for (auto& x : list.items()) t += x["id"].str() + "  " + x["title_en"].str() + " (" + x["mood_en"].str() + ") by " + x["author"].str() + ", " + x["license"].str() + "\n";
        emit(Value::object({{"music", list}}), t.empty() ? "no music found (models/music/music.tsv)\n" : t);
        return 0;
    }
    JourneyOptions o;
    o.months = a.has("months") ? int(a.num("months", 60)) : int(a.num("years", 5) * 12);
    o.from = a.get("from");
    o.to = a.get("to");
    if (!o.to.empty() && o.from.empty()) throw Usage("--to needs --from");
    o.all = a.has("all");
    o.min_photos = int(std::max<int64_t>(1, a.num("min", o.all ? 1 : 10)));
    o.max_stops = int(std::clamp<int64_t>(a.num("max", 0), 0, 60));
    o.hide_home = !a.has("show-home");
    o.no_people = !a.has("with-people");
    Value j;
    if (a.has("stops")) {                              // from a file that `journey --json` wrote (or a made-up one), not from the catalogue
        std::string text, err;
        if (!platform::read_file(platform::absolute(a.get("stops")), text, err)) throw Usage("--stops FILE: " + err);
        j = Value::parse(text);
        if (!j["stops"].size()) throw Usage("--stops FILE: no stops in it");
    } else j = journey(lib, o);
    std::string t;
    for (auto& s : j["stops"].items())
        t += s["start"].str() + " .. " + s["end"].str() + "  " + std::to_string(s["pictures"].integer()) + " pictures  " + s["place"].str() + "\n";
    t += std::to_string(j["stops"].size()) + " stops (" + std::to_string(j["found"].integer()) + " found) " + j["from"].str() + " .. " + j["to"].str() +
         ", " + std::to_string(j["cities"].integer()) + " cities, " + std::to_string(j["countries"].integer()) + " countries" +
         (o.hide_home ? "; where you live is left out (--show-home keeps it)" : "") + "\n";
    const std::string ending_lang = a.get("lang", "zh"), style = a.get("ending-style", "poetic");
    if (!known_lang(ending_lang)) throw Usage("--lang zh, tw, ja or en");
    if (style != "poetic" && style != "plain" && style != "playful" && style != "family" && style != "newyear") throw Usage("--ending-style poetic, plain, playful, family or newyear");
    const Value facts = journey_facts(j);
    const auto endings = journey_endings(facts, ending_lang, style);
    if (a.has("endings")) {                            // what the way adds up to, and lines that say it
        Value lines = Value::array();
        std::string u;
        for (auto& x : endings) { lines.push(x); u += x + "\n"; }
        emit(Value::object({{"facts", facts}, {"lines", lines}}), u);
        return 0;
    }
    if (!a.has("video") && !a.has("project")) {
        emit(j, t + "kairophoto journey --video journey.mp4 makes the film (KairoFrame renders it)\n");
        return 0;
    }
    JourneyFilm film;
    film.lang = a.get("lang", "zh");
    if (!known_lang(film.lang)) throw Usage("--lang zh, tw, ja or en");
    const std::string size = a.get("size", "1080x1920");
    if (std::sscanf(size.c_str(), "%dx%d", &film.width, &film.height) != 2 || film.width < 320 || film.height < 320 || film.width > 3840 || film.height > 3840)
        throw Usage("--size WIDTHxHEIGHT, like 1080x1920 (9:16), 1080x1080 or 1920x1080");
    film.seconds = double(a.num("seconds", 0));
    film.photos = !a.has("no-photos");
    film.brand = !a.has("no-brand");
    film.sounds = !a.has("no-sounds");
    if (a.has("photo-seconds")) {                       // seconds, 2.5 too
        char* end = nullptr;
        const std::string v = a.get("photo-seconds");
        film.photo_seconds = std::strtod(v.c_str(), &end);
        if (end == v.c_str() || *end || film.photo_seconds < 1 || film.photo_seconds > 15) throw Usage("--photo-seconds: 1 to 15, like 3 or 2.5");
    }
    film.ending = a.has("ending") ? a.get("ending") : endings.empty() ? "" : endings[0];
    if (film.ending == "none") film.ending.clear();
    film.ending_template = a.get("ending-template", "star");
    if (!known_ending(lib, film.ending_template)) throw Usage("--ending-template: one of `kairophoto films templates`");
    film.opening = a.get("opening", "globe"); film.closing = a.get("closing", "none");
    if (film.opening != "globe" && film.opening != "twist" && film.opening != "none") throw Usage("--opening globe, twist or none");
    if (film.closing != "globe" && film.closing != "none") throw Usage("--closing globe or none");
    if (film.opening == "none") film.opening.clear();
    if (film.closing == "none") film.closing.clear();
    if (a.has("music")) {
        film.music = journey_music_file(lib, a.get("music"));
        if (film.music.empty()) throw Usage("--music: one of `kairophoto journey --music list`, or an audio file (mp3, m4a, wav, ogg, flac)");
    }
    const std::string sep = platform::native("/");
    const std::string dir = a.has("project") ? platform::absolute(a.get("project"))
                                              : lib.data() + sep + "journey" + sep + "film-" + j["from"].str() + "-" + j["to"].str();
    std::string err;
    double seconds = 0;
    if (a.has("project") || !a.has("video")) {
        seconds = write_journey_project(lib, j, film, find_tools(), dir, err);
        if (seconds < 0) throw std::runtime_error(err);
        j.set("project", dir);
    }
    if (a.has("video")) {
        const std::string out = platform::absolute(a.get("video"));
        const std::string poster = out.substr(0, out.find_last_of('.')) + ".png";
        const std::string work = out.substr(0, out.find_last_of('.')) + "-parts";
        platform::on_interrupt([] { g_stop = true; std::fprintf(stderr, "\nstopping\n"); });
        const bool ok = make_film(lib, j, film, find_tools(), work, out, poster, [](const FilmProgress& p) {
            if (p.sound) std::fprintf(stderr, "\rthe sound                                    \n");
            else std::fprintf(stderr, "\rrendering: part %d of %d   ", p.part, p.parts);
        }, &g_stop, seconds, err);
        std::error_code ec;
        std::filesystem::remove_all(std::filesystem::path(std::u8string(work.begin(), work.end())), ec);
        if (!ok) throw std::runtime_error(err);
        j.set("video", out);
        j.set("poster", poster);
        t += "the film: " + out + " (" + std::to_string(int(seconds)) + " s), its picture: " + poster + "\n";
    } else t += "the project: " + dir + " (kairoframe render " + dir + " makes the film)\n";
    j.set("seconds", seconds);
    emit(j, t);
    return 0;
}

// the journey films that the web page keeps: asked of its program, which makes them
int cmd_films(int argc, char** argv) {
    Args a = parse(argc, argv, {"port", "text", "style", "template", "size", "at", "o", "years", "months", "from", "to", "min", "max", "lang", "music", "photo-seconds", "title", "opening", "closing", "spec", "opening-spec", "closing-spec"},
                   {"none", "wait", "all", "show-home", "with-people", "no-photos", "no-sounds"});
    const std::string what = a.pos.empty() ? "list" : a.pos[0], id = a.pos.size() > 1 ? a.pos[1] : "";
    Library lib = open_library(a);
    const int port = int(a.num("port", 8642));
    auto one = [&](const Value& f) {
        return f["id"].str() + "  " + f["state"].str() + "  " + (f["title"].str().empty() ? f["years_text"].str() : f["title"].str()) + "  " + std::to_string(f["stops"].integer()) + " stops" +
               (f["ending"]["text"].str().empty() ? "" : "  \"" + f["ending"]["text"].str() + "\"") + (f["can_end"].boolean() ? "" : "  (its ending cannot be changed: make it again)") + "\n";
    };
    auto spec = [&](const char* k, bool closing) {       // one's own words for the opening or the closing, from a file
        std::string text, err;
        if (!platform::read_file(platform::absolute(a.get(k)), text, err)) throw Usage(std::string("--") + k + " FILE: " + err);
        try { return own_bookend(Value::parse(text), closing); } catch (const std::exception& e) { throw Usage(std::string("--") + k + ": " + e.what()); }
    };
    auto known_look = [&](const std::string& t) { if (!known_ending(lib, t)) throw Usage("--template: one of `kairophoto films templates`"); };
    // until it is made (or failed), when asked
    auto follow = [&](Value f) {
        const std::string film = f["id"].str();
        int64_t shown = -1;
        while (a.has("wait") && (f["state"].str() == "queued" || f["state"].str() == "making")) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            f = ask_server(lib, port, "/api/films/" + film);
            if (f["part"].integer() != shown) { shown = f["part"].integer(); std::fprintf(stderr, "\r%s %lld / %lld   ", f["stage"].str().c_str(), (long long)shown, (long long)f["parts"].integer()); }
        }
        if (shown >= 0) std::fprintf(stderr, "\n");
        if (f["state"].str() == "failed") throw std::runtime_error(f["error"].str());
        if (const std::string bad = f["bad_look"].str(); a.has("wait") && !bad.empty()) {
            const std::string why = "the template \"" + bad + "\" does not work (kairophoto films preview " + film + " --template " + bad + " --o x.jpg says why): ";
            if (what == "ending") throw std::runtime_error(why + "the film is as it was");
            std::fprintf(stderr, "note: %s\n", (why + "the star map is used").c_str());
        }
        emit(f, one(f));
        return 0;
    };
    if (what == "list") {
        const Value v = ask_server(lib, port, "/api/films");
        std::string t;
        for (auto& f : v["films"].items()) t += one(f);
        emit(v, t.empty() ? "no films yet\n" : t);
        return 0;
    }
    if (what == "templates") {
        Value v = Value::array();
        std::string t;
        for (auto& e : kEndings) { v.push(Value::object({{"id", e.id}, {"zh", e.zh}, {"en", e.en}, {"own", false}})); t += e.id + "  " + e.zh + "  " + e.en + "\n"; }
        for (auto& e : own_endings(lib)) { v.push(Value::object({{"id", e.id}, {"zh", e.zh}, {"en", e.en}, {"own", true}})); t += e.id + "  " + e.zh + "  " + e.en + "  (own)\n"; }
        platform::make_dirs(own_endings_dir(lib));
        emit(Value::object({{"templates", v}, {"folder", own_endings_dir(lib)}}), t + "one's own: " + own_endings_dir(lib) + "\n");
        return 0;
    }
    if (what == "make") {
        Value b = Value::object();
        for (const char* k : {"from", "to", "lang", "size", "music"}) if (a.has(k)) b.set(k, a.get(k));
        if (!a.has("from")) b.set("months", a.has("months") ? a.num("months", 60) : a.num("years", 5) * 12);
        for (const char* k : {"min", "max"}) if (a.has(k)) b.set(k, a.num(k, 0));
        if (a.has("photo-seconds")) b.set("photo_seconds", std::atof(a.get("photo-seconds").c_str()));
        b.set("all", a.has("all")); b.set("show_home", a.has("show-home")); b.set("with_people", a.has("with-people"));
        b.set("photos", !a.has("no-photos")); b.set("sounds", !a.has("no-sounds"));
        if (a.has("template")) known_look(a.get("template"));
        b.set("opening", a.get("opening", "globe")); b.set("closing", a.get("closing", "none"));
        b.set("ending", Value::object({{"off", a.has("none")}, {"text", a.get("text")}, {"style", a.get("style", "poetic")}, {"template", a.get("template", "star")}}));
        return follow(ask_server(lib, port, "/api/films", b));
    }
    if (what != "facts" && what != "ending" && what != "opening" && what != "closing" && what != "preview" && what != "remake" && what != "stop" && what != "go-on" && what != "rename") throw Usage("films: list, make, facts, opening, ending, closing, preview, templates, remake, stop, go-on or rename");
    if (id.compare(0, 8, "journey-") != 0 || id.find_first_not_of("0123456789x-", 8) != std::string::npos) throw Usage("films " + what + " ID: an id of `kairophoto films`");
    const std::string path = "/api/films/" + id;
    if (what == "facts") {
        const Value f = ask_server(lib, port, path);
        Value v = ask_server(lib, port, path + "/endings?style=" + a.get("style", "poetic"));
        v.set("lang", f["options"]["lang"].str("zh"));
        v.set("places", f["places"]);
        v.set("bookends", ask_server(lib, port, path + "/bookends"));
        v.set("ending", f["ending"]);
        std::string t = v["facts"].dump() + "\n";
        for (auto& x : v["lines"].items()) t += x.str() + "\n";
        emit(v, t);
        return 0;
    }
    if (what == "preview") {
        // drawn here, from the film's own stops
        if (ask_server(lib, port, "/api/endings")["catalogue"].str() != lib.data()) throw std::runtime_error("the page on port " + std::to_string(port) + " has another catalogue: --data, or --port");
        const Value f = ask_server(lib, port, path);
        std::string text, err;
        if (!platform::read_file(lib.data() + platform::native("/journey/") + id + ".journey", text, err)) throw std::runtime_error("the stops of this film were not kept: kairophoto films remake " + id);
        JourneyFilm film;
        film.lang = a.get("lang", f["options"]["lang"].str("zh"));
        if (!known_lang(film.lang)) throw Usage("--lang zh, tw, ja or en");
        const std::string size = a.get("size", f["options"]["size"].str("1080x1920"));
        if (size != "1080x1920" && size != "1080x1080" && size != "1920x1080") throw Usage("--size 1080x1920, 1080x1080 or 1920x1080");
        std::sscanf(size.c_str(), "%dx%d", &film.width, &film.height);
        const Value j = Value::parse(text);
        film.ending = a.has("text") ? a.get("text") : f["ending"]["text"].str();
        if (film.ending.empty()) { const auto l = journey_endings(journey_facts(j), film.lang, a.get("style", "poetic")); if (!l.empty()) film.ending = l[0]; }
        film.ending_template = a.get("template", f["ending"]["template"].str().empty() ? "star" : f["ending"]["template"].str());
        known_look(film.ending_template);
        const std::string to = platform::absolute(a.get("o", "ending.jpg"));
        if (to.size() < 4 || to.compare(to.size() - 4, 4, ".jpg") != 0) throw Usage("--o: a .jpg file");
        if (a.has("opening") || a.has("closing") || a.has("opening-spec") || a.has("closing-spec")) {    // a moment of how it would open, or close
            auto now = [&](const char* k) { const std::string s = f["options"][k].str(); return s == "none" ? std::string() : s; };
            film.opening = a.get("opening", now("opening")); film.closing = a.get("closing", now("closing"));
            film.opening_own = f["options"]["opening_own"]; film.closing_own = f["options"]["closing_own"];
            if (a.has("opening-spec")) { film.opening = "own"; film.opening_own = spec("opening-spec", false); }
            if (a.has("closing-spec")) { film.closing = "own"; film.closing_own = spec("closing-spec", true); }
            const auto can = journey_openings(j, film.lang);
            if (!film.opening.empty() && film.opening != "own" && std::find(can.begin(), can.end(), film.opening) == can.end()) throw Usage("--opening: one that suits this film (kairophoto films facts " + id + ": bookends)");
            if (!film.closing.empty() && film.closing != "globe" && film.closing != "own") throw Usage("--closing globe");
            const bool end = a.has("closing") || a.has("closing-spec");
            if (!bookend_picture(lib, j, film, end, a.has("at") ? std::atof(a.get("at").c_str()) : 5.5, to, err)) throw std::runtime_error(err);
            emit(Value::object({{"image", to}, {"of", end ? "closing" : "opening"}}), to + "\n");
            return 0;
        }
        if (!ending_picture(lib, j, film, a.has("at") ? std::atof(a.get("at").c_str()) : 7.0, to, err)) throw std::runtime_error(err);
        emit(Value::object({{"image", to}, {"text", film.ending}, {"template", film.ending_template}}), to + "\n");
        return 0;
    }
    Value b = Value::object({{"action", what == "go-on" ? "go_on" : what}});
    if (what == "rename") b.set("title", a.get("title"));
    if (what == "ending") {
        if (!a.has("text") && !a.has("none") && !a.has("style") && !a.has("template")) throw Usage("films ending ID --text TEXT (or --none, or --style)");
        const Value now = ask_server(lib, port, path)["ending"];
        const std::string look = a.get("template", now["template"].str().empty() ? "star" : now["template"].str());
        known_look(look);
        // another look alone: the line stays
        b.set("text", a.has("text") ? a.get("text") : a.has("style") ? "" : now["text"].str());
        b.set("style", a.get("style", "poetic")); b.set("template", look); b.set("off", a.has("none"));
    }
    if (what == "opening" || what == "closing") {
        const std::string s = a.has("spec") ? "own" : a.get("style");
        if (s == "own") b.set(what + "_own", spec("spec", what == "closing"));
        else if (s != "none" && s != "globe" && (s != "twist" || what == "closing")) throw Usage(what == "opening" ? "films opening ID --style globe, twist or none" : "films closing ID --style globe or none");
        b.set("action", "bookends"); b.set(what, s);
    }
    return follow(ask_server(lib, port, path, b));
}

// one photo as a small poster in one of card.js's templates
int cmd_card(int argc, char** argv) {
    Args a = parse(argc, argv, {"template", "caption", "lang", "o"}, {"list", "info", "no-place"});
    if (a.has("list")) {
        Value v = Value::array();
        std::string t;
        for (auto& c : card_templates()) { v.push(Value::object({{"id", c.id}, {"category", c.category}, {"zh", c.zh}, {"en", c.en}})); t += c.category + "\t" + c.id + "\t" + c.zh + "\t" + c.en + "\n"; }
        emit(Value::object({{"templates", v}}), t);
        return 0;
    }
    const auto ids = ids_from(a.pos, 0);
    if (ids.size() != 1) throw Usage("one photo's id is needed");
    CardOptions o;
    o.tmpl = a.get("template", "auto");
    bool known = o.tmpl == "auto";
    for (auto& t : card_templates()) known = known || o.tmpl == t.id;
    if (!known) throw Usage("--template: one of kairophoto card --list");
    o.lang = a.get("lang", "zh");
    if (!known_lang(o.lang)) throw Usage("--lang zh, tw, ja or en");
    o.caption = a.get("caption");
    o.place = !a.has("no-place");
    std::string out = a.get("o");
    if (!out.empty()) {
        out = platform::absolute(out);
        const std::string e = out.substr(out.size() < 4 ? 0 : out.size() - 4);
        if (e != ".jpg" && e != ".JPG") throw Usage("--o: a .jpg file");
    }
    Library lib = open_library(a);
    if (a.has("info")) { const Value v = card_info(lib, ids[0], o.lang, o.place); emit(v, v.dump() + "\n"); return 0; }
    const Value v = make_card(lib, ids[0], o, find_tools(), out);
    emit(v, "the poster: " + v["image"].str() + "\n");
    return 0;
}

// one photo as a New Year's poster; --prepare: what is needed to write its caption
int cmd_poster(int argc, char** argv) {
    Args a = parse(argc, argv, {"template", "caption", "lang", "year", "o"}, {"prepare", "no-place", "no-brand"});
    const auto ids = ids_from(a.pos, 0);
    if (ids.size() != 1) throw Usage("one photo's id is needed");
    Library lib = open_library(a);
    if (a.has("prepare")) {
        const Value v = prepare_poster(lib, ids[0], find_tools());
        emit(v, v["image"].str() + "\n" + v["taken"].str() + "  " + v["place"].str() + "\n");
        return 0;
    }
    PosterOptions o;
    if (a.has("template")) {
        o.tmpl = a.get("template");
        std::string all;
        bool known = false;
        for (auto& t : kPosterTemplates) { known = known || o.tmpl == t.id; all += (all.empty() ? "" : ", ") + std::string(t.id); }
        if (!known) throw Usage("--template: " + all);
    }
    o.lang = a.get("lang", "zh");
    if (!known_lang(o.lang)) throw Usage("--lang zh, tw, ja or en");
    o.caption = a.get("caption");
    o.year = int(a.num("year", 0));
    if (o.year && (o.year < 1000 || o.year > 9999)) throw Usage("--year: four figures, like 2027");
    o.place = !a.has("no-place");
    o.brand = !a.has("no-brand");
    std::string out = a.get("o");
    if (!out.empty()) {
        out = platform::absolute(out);
        const std::string e = out.substr(out.size() < 4 ? 0 : out.size() - 4);
        if (e != ".jpg" && e != ".JPG") throw Usage("--o: a .jpg file");
    }
    const Value v = make_poster(lib, ids[0], o, find_tools(), out);
    emit(v, "the poster: " + v["image"].str() + "\n");
    return 0;
}

int cmd_places(int argc, char** argv) {
    Args a = parse(argc, argv, {"limit"}, {});
    Library lib = open_library(a);
    Value p = lib.places(int(a.num("limit", 100)));
    std::string t;
    for (auto& x : p["list"].items()) {
        char line[64];
        snprintf(line, sizeof line, "%7lld  ", (long long)x["count"].integer());
        t += line + x["place"].str() + "  (" + x["place_en"].str() + ")\n";
    }
    t += std::to_string(p["with_gps"].integer()) + " files with a GPS position";
    if (p["unnamed"].integer()) t += ", " + std::to_string(p["unnamed"].integer()) + platform::native(" not named yet (no models/places.tsv)");
    emit(p, t + "\n");
    return 0;
}

// people                     the persons in two pictures or more
// people name <id> <name>    people merge <id> <into-id>    people hide|show <id>    people not <face-id>
int cmd_people(int argc, char** argv) {
    Args a = parse(argc, argv, {"min"}, {"hidden"});
    Library lib = open_library(a);
    if (!a.pos.empty()) {
        const std::string what = a.pos[0];
        auto id = [&](size_t i) {
            if (a.pos.size() <= i) throw Usage("kairophoto people " + what + " needs an id");
            return ids_from({a.pos[i]}, 0)[0];
        };
        Value r = Value::object({{"ok", true}});
        if (what == "name") {
            std::string name;
            for (size_t i = 2; i < a.pos.size(); i++) name += (name.empty() ? "" : " ") + a.pos[i];
            lib.name_person(id(1), name);
        } else if (what == "merge") lib.merge_persons(id(1), id(2));
        else if (what == "hide" || what == "show") lib.hide_person(id(1), what == "hide");
        else if (what == "not") lib.remove_face(id(1));
        else throw Usage("unknown: people " + what);
        emit(r, "done\n");
        return 0;
    }
    Value p = lib.persons(int(a.num("min", 2)), a.has("hidden"));
    std::string t;
    for (auto& x : p["list"].items()) {
        char line[96];
        snprintf(line, sizeof line, "%8lld  %5lld pictures  ", (long long)x["person"].integer(), (long long)x["files"].integer());
        t += line + (x.has("name") ? x["name"].str() : std::string("(no name)")) + (x["hidden"].boolean() ? "  [hidden]" : "") + "\n";
    }
    t += std::to_string(p["persons"].integer()) + " persons, " + std::to_string(p["faces"].integer()) +
         " faces; kairophoto query --person ID lists one's pictures\n";
    emit(p, t);
    return 0;
}

int cmd_explain(int argc, char** argv) {
    Args a = parse(argc, argv, {}, {});
    if (a.pos.size() != 1) throw Usage("kairophoto explain <id>");
    Library lib = open_library(a);
    Value f = lib.file(ids_from(a.pos, 0)[0]);
    if (f.is_null()) throw std::runtime_error("no such file in the catalogue");
    Value why = Value::array();
    const double sh = f["sharpness"].num(), br = f["brightness"].num();
    for (auto& fl : f["flags"].items()) {
        const std::string k = fl.str();
        char b[200];
        if (k == "blurry") snprintf(b, sizeof b, "blurry: sharpness %.0f is under %.0f (variance of the Laplacian at 320 px)", sh, kBlurryBelow);
        else if (k == "dark") snprintf(b, sizeof b, "dark: mean brightness %.0f under %.0f, most pixels near black", br, kDarkMeanBelow);
        else if (k == "overexposed") snprintf(b, sizeof b, "overexposed: more than %.0f%% of the pixels blown out", kBrightFracOver * 100);
        else if (k == "tiny") snprintf(b, sizeof b, "tiny: the long side is under %d px", kTinyLongBelow);
        else if (k == "short_video") snprintf(b, sizeof b, "short video: under %.1f s", kShortVideoUnder);
        else if (k == "screenshot") snprintf(b, sizeof b, "screenshot: no camera in its metadata, and a screen's size, a screenshot's name or iOS's screenshot mark");
        else if (k == "selfie") snprintf(b, sizeof b, "selfie: taken with the front camera (lens: %s)", f["lens"].str().c_str());
        else if (k == "no_date") snprintf(b, sizeof b, "no date in the file: its time is the file's modification time");
        else snprintf(b, sizeof b, "%s", k.c_str());
        why.push(std::string(b));
    }
    if (f.has("faces")) {
        char b[120];
        snprintf(b, sizeof b, "faces: %lld (the largest covers %.1f%% of the picture)", (long long)f["faces"].integer(), f["face_area"].num() * 100);
        why.push(std::string(b));
    }
    if (f.has("labels")) {
        std::string l = "what it shows (CLIP):";
        for (auto& m : f["labels"].members()) { char b[48]; snprintf(b, sizeof b, " %s %.0f%%", m.first.c_str(), m.second.num() * 100); l += b; }
        why.push(l);
    }
    f.set("why", why);
    std::string t = f["path"].str() + "\n  category: " + f["category"].str() + ", taken " + f["taken"].str() + ", " + std::to_string(f["width"].integer()) + "x" +
                    std::to_string(f["height"].integer()) + ", " + gb(f["size"].integer()) + "\n";
    for (auto& w : why.items()) t += "  " + w.str() + "\n";
    if (f.has("group")) t += "  in a group of " + std::to_string(f["group_files"].size()) + " (" + f["group_kind"].str() + ")" + (f["best"].boolean() ? ": the one to keep\n" : "\n");
    if (f["suggest_delete"].boolean()) t += "  suggested for deletion: " + f["reason"].str() + "\n";
    if (f.has("error")) t += "  error: " + f["error"].str() + "\n";
    emit(f, t);
    return 0;
}

// the extra exact copies, each checked on disk against the one kept, then moved (see Library::trash_copies)
int cmd_trash_copies(Args& a) {
    Library lib = open_library(a);
    const bool dry = a.has("dry-run");
    Value plan = lib.trash_copies(true, 0, 0);
    if (dry) {
        emit(plan, std::to_string(plan["files"].integer()) + " extra copies in " + std::to_string(plan["groups"].integer()) + " groups of exact copies, " +
                       gb(plan["bytes"].integer()) + "\nwithout --dry-run (and with --yes) each is compared byte for byte with the copy kept, then moved to the trash\n");
        return 0;
    }
    if (!a.has("yes")) throw Usage("--copies moves " + std::to_string(plan["files"].integer()) + " files: look first with --dry-run, then add --yes");
    int64_t after = 0, checked = 0, moved = 0, moved_bytes = 0;
    Value skipped = Value::array();
    do {
        Value r = lib.trash_copies(false, after, 5000);
        checked += r["checked"].integer(); moved += r["moved"].integer(); moved_bytes += r["moved_bytes"].integer();
        for (auto& x : r["skipped"].items()) if (skipped.size() < 200) skipped.push(x);
        after = r["next"].integer();
        if (!g_json) std::fprintf(stderr, "  checked %lld, moved %lld (%s)\r", (long long)checked, (long long)moved, gb(moved_bytes).c_str());
    } while (after);
    std::string t = "\n";
    for (auto& x : skipped.items()) t += "  left: " + x["path"].str() + "  (" + x["error"].str() + ")\n";
    t += std::to_string(moved) + " of " + std::to_string(checked) + " copies moved to the trash, " + gb(moved_bytes) + "\n";
    emit(Value::object({{"groups", plan["groups"]}, {"checked", checked}, {"moved", moved}, {"moved_bytes", moved_bytes}, {"skipped", skipped}, {"dry_run", false}}), t);
    return 0;
}

// deleting what is in the trash for good: the copies of files still kept, or with --all everything (Library::empty_trash)
int cmd_empty_trash(int argc, char** argv) {
    Args a = parse(argc, argv, {}, {"dry-run", "all", "yes"});
    Library lib = open_library(a);
    const bool all = a.has("all"), dry = a.has("dry-run");
    Value plan = lib.empty_trash(all, true, 0, 0);
    const int64_t n = all ? plan["files"].integer() : plan["copies"].integer();
    if (dry) {
        emit(plan, "in the trash: " + std::to_string(plan["files"].integer()) + " files, " + gb(plan["bytes"].integer()) + "; " +
                       std::to_string(plan["copies"].integer()) + " of them (" + gb(plan["copies_bytes"].integer()) + ") copies of a file still kept\n" +
                       (all ? "--all deletes all of them for good\n"
                            : "without --dry-run (and with --yes) the copies are checked byte for byte against the kept file, then deleted for good; --all: every file\n"));
        return 0;
    }
    if (!a.has("yes")) throw Usage("this deletes " + std::to_string(n) + " files for good: look first with --dry-run, then add --yes");
    int64_t after = 0, checked = 0, deleted = 0, deleted_bytes = 0;
    Value skipped = Value::array();
    do {
        Value r = lib.empty_trash(all, false, after, 5000);
        checked += r["checked"].integer(); deleted += r["deleted"].integer(); deleted_bytes += r["deleted_bytes"].integer();
        for (auto& x : r["skipped"].items()) if (skipped.size() < 200) skipped.push(x);
        after = r["next"].integer();
        if (!g_json) std::fprintf(stderr, "  checked %lld, deleted %lld (%s)\r", (long long)checked, (long long)deleted, gb(deleted_bytes).c_str());
    } while (after);
    std::string t = "\n";
    for (auto& x : skipped.items()) t += "  kept: " + x["path"].str() + "  (" + x["error"].str() + ")\n";
    t += std::to_string(deleted) + " files deleted for good, " + gb(deleted_bytes) + "\n";
    emit(Value::object({{"all", all}, {"checked", checked}, {"deleted", deleted}, {"deleted_bytes", deleted_bytes}, {"skipped", skipped}, {"dry_run", false}}), t);
    return 0;
}

int cmd_trash(int argc, char** argv, bool to_trash) {
    Args a = parse(argc, argv, {}, {"dry-run", "suggested", "yes", "copies"});
    if (a.has("copies")) {
        if (!to_trash) throw Usage("--copies is for trash");
        return cmd_trash_copies(a);
    }
    Library lib = open_library(a);
    std::vector<int64_t> ids = ids_from(a.pos, 0);
    if (a.has("suggested")) {
        if (!to_trash) throw Usage("--suggested is for trash");
        Value r = lib.query(Value::object({{"suggest", true}, {"limit", int64_t(5000)}}));
        for (auto& f : r["files"].items()) ids.push_back(f["id"].integer());
        if (!a.has("dry-run") && !a.has("yes")) throw Usage("--suggested moves " + std::to_string(ids.size()) + " files: look first with --dry-run, then add --yes");
    }
    if (ids.empty()) throw Usage(std::string("which files? kairophoto ") + (to_trash ? "trash" : "restore") + " <id>... (ids from query, dupes or the web page)");
    const bool dry = a.has("dry-run");
    Value r = to_trash ? lib.trash(ids, dry) : lib.restore(ids, dry);
    std::string t;
    int ok = 0;
    for (auto& x : r.items()) {
        ok += x["ok"].boolean();
        t += std::string(x["ok"].boolean() ? (dry ? "  would move " : "  moved ") : "  failed ") + x["path"].str(x["from"].str()) + "  ->  " +
             x["to"].str(x["path"].str()) + (x.has("error") ? "  (" + x["error"].str() + ")" : "") + "\n";
    }
    t += std::to_string(ok) + " of " + std::to_string(r.size()) + (dry ? " would be moved (dry run)\n" : " moved\n");
    emit(Value::object({{"results", r}, {"dry_run", dry}}), t);
    return ok == int(r.size()) ? 0 : 1;
}

int cmd_config(int argc, char** argv) {
    Args a = parse(argc, argv, {}, {});
    Library lib = open_library(a);
    if (a.pos.size() == 2 && a.pos[0] == "trash") {
        const std::string dir = platform::absolute(a.pos[1]);
        if (!platform::make_dirs(dir)) throw std::runtime_error("cannot make the folder " + dir);
        for (auto& r : lib.roots()) {
            const std::string rk = platform::key_of(r.second) + platform::native("/"), dk = platform::key_of(dir) + platform::native("/");
            if (dk.compare(0, rk.size(), rk) == 0) std::fprintf(stderr, "note: %s is inside the scanned folder %s; scans leave it out\n", dir.c_str(), r.second.c_str());
        }
        lib.set_setting("trash_dir", dir);
        emit(Value::object({{"trash_dir", dir}}), "trash folder: " + dir + "\n");
        return 0;
    }
    if (a.pos.size() == 2 && a.pos[0] == "device") {
        const std::string d = a.pos[1];
        if (d != "CPU" && d != "GPU" && d != "NPU" && d != "AUTO" && d != "CUDA" && d.rfind("CUDA:", 0) != 0 && d != "default")
            throw Usage("device: CPU, GPU (Intel graphics), NPU, AUTO, CUDA (NVIDIA graphics; CUDA:1 the second card), or default "
                        "(NVIDIA graphics when usable, else the CPU)");
        lib.set_setting("ai_device", d == "default" ? "" : d);
        emit(Value::object({{"ai_device", d == "default" ? "" : d}}),
             "AI device: " + (d == "default" ? std::string("default (NVIDIA graphics when usable, else the CPU)") : d) + "\n");
        return 0;
    }
    if (a.pos.empty() || (a.pos.size() == 1 && a.pos[0] == "show")) {
        Value v = Value::object({{"catalogue", lib.data()}, {"trash_dir", lib.setting("trash_dir")}, {"ai_device", lib.setting("ai_device", "")}});
        emit(v, "catalogue: " + lib.data() + "\ntrash folder: " + (lib.setting("trash_dir").empty() ? "(not set)" : lib.setting("trash_dir")) + "\n");
        return 0;
    }
    throw Usage("kairophoto config trash <folder> | config device CPU|GPU|NPU|AUTO|CUDA|default | config show");
}

int cmd_serve(int argc, char** argv) {
    Args a = parse(argc, argv, {"port", "host"}, {"no-token"});
    Library lib = open_library(a);
    ServeOptions o;
    o.no_token = a.has("no-token");
    o.port = int(a.num("port", 8642));
    o.host = a.get("host", "0.0.0.0");
    return serve(lib, o);
}

// where things went wrong: files that cannot be read, files gone, the AI's failures and the log (Library::errors)
int cmd_errors(int argc, char** argv) {
    Args a = parse(argc, argv, {"since", "limit"}, {});
    Library lib = open_library(a);
    // --since 7d (the default) | 12h | all: how far back in the log
    const std::string since = a.get("since", "7d");
    int64_t since_ms = 0;
    if (since != "all") {
        char* end = nullptr;
        const double n = std::strtod(since.c_str(), &end);
        const std::string unit = end ? end : "";
        if (end == since.c_str() || n < 0 || (unit != "d" && unit != "h")) throw Usage("--since takes a number of days or hours (7d, 12h) or all");
        since_ms = platform::now_ms() - int64_t(n * (unit == "d" ? 86400000.0 : 3600000.0));
    }
    const int limit = int(std::clamp<int64_t>(a.num("limit", 3), 0, 100));
    Value r = lib.errors(since_ms, limit);
    r.set("catalogue", lib.data());
    auto groups = [&](const Value& part, const char* key, std::string& t) {
        for (auto& g : part["groups"].items()) {
            t += "  " + std::to_string(g["count"].integer()) + "\t" + g[key].str() + "\n";
            if (g.has("explain")) t += "\t" + g["explain"].str() + "\n";
            if (g.has("todo")) t += "\twhat to do: " + g["todo"].str() + "\n";
            for (auto& x : g["examples"].items()) t += "\te.g. " + x.str() + "\n";
        }
    };
    std::string t = "Where things went wrong (catalogue " + lib.data() + ")\n\n";
    t += "Files that cannot be read: " + std::to_string(r["unreadable"]["count"].integer()) + "\n";
    groups(r["unreadable"], "cause", t);
    t += "\nFiles gone: " + std::to_string(r["missing"]["count"].integer()) + (r["missing"]["count"].integer() ? "  (" + r["missing"]["explain"].str() + ")" : "") + "\n";
    groups(r["missing"], "folder", t);
    t += "\nThe AI and the face pass: " + std::to_string(r["ai"]["count"].integer()) + " files\n";
    groups(r["ai"], "cause", t);
    const Value& lg = r["log"];
    t += "\nThe log " + lg["file"].str() + (since == "all" ? std::string(", everything") : ", since " + lg["since"].str()) + ": " +
         std::to_string(lg["count"].integer()) + " entries\n";
    groups(lg, "cause", t);
    if (lg["recent"].size()) {
        t += "  the last ones:\n";
        for (auto& x : lg["recent"].items()) t += "\t" + x["time"].str() + "  " + x["step"].str() + "  " + x["where"].str() + "  " + x["what"].str() + "\n";
    }
    emit(r, t);
    return 0;
}

int cmd_doctor(int argc, char** argv) {
    Args a = parse(argc, argv, {}, {});
    Value checks = Value::array();
    std::string t;
    bool all = true;
    auto add = [&](const std::string& what, bool ok, const std::string& detail) {
        checks.push(Value::object({{"check", what}, {"ok", ok}, {"detail", detail}}));
        t += std::string(ok ? "ok    " : "FAIL  ") + what + ": " + detail + "\n";
        all = all && ok;
    };
    try { Library lib = open_library(a); add("catalogue", true, lib.data()); add("trash folder", !lib.setting("trash_dir").empty(), lib.setting("trash_dir", "not set: kairophoto config trash <folder>")); }
    catch (const std::exception& e) { add("catalogue", false, e.what()); }
    const Tools tl = find_tools();
    add("ffmpeg", !tl.ffmpeg.empty(), tl.ffmpeg.empty() ? "not found: videos (and gif, bmp, tiff) are listed without details" : tl.ffmpeg);
    add("ffprobe", !tl.ffprobe.empty(), tl.ffprobe.empty() ? "not found" : tl.ffprobe);
    try {
        Library lib = open_library(a);
        AiReport ar = ai_status(lib);
        add("AI (" + (ar.runtime.empty() ? std::string("no runtime in this build") : ar.runtime) + ")", ar.available,
            ar.available ? "models " + ar.models + ", device " + ar.device + (ar.automatic ? " (default: no device set)" : "") : ar.why_not);
        // NVIDIA graphics: tried on the CLIP image encoder. Not usable while asked: the AI runs on the CPU instead
        const std::string onnx = ar.models + platform::native("/clip/image.onnx");
        if (ar.available && ai::gpu_build() && platform::exists(onnx)) {
            // asked: set to CUDA (a FAIL when it cannot be used); else the default picks it when usable, or the CPU was set
            const bool cuda = ar.device == "CUDA" || ar.device.rfind("CUDA:", 0) == 0, asked = cuda && !ar.automatic;
            const std::string why = ai::gpu_check(onnx, cuda ? ar.device : "CUDA");
            if (why.empty()) add("NVIDIA graphics (CUDA)", true, cuda ? (asked ? "in use" : "in use (the default)") : "usable: kairophoto config device default");
            else add("NVIDIA graphics (CUDA)", !asked, (asked ? "not usable, the AI falls back to the CPU: " : "not usable here, the AI uses the CPU: ") + why);
        }
        if (ar.available) {
            const bool faces = platform::exists(ar.models + platform::native("/face/face-reidentification-retail-0095.xml")) &&
                               platform::exists(ar.models + platform::native("/face/landmarks-regression-retail-0009.xml"));
            add("people (faces sorted by person)", faces, faces ? "face-reidentification-retail-0095" : platform::native("models/face lacks face-reidentification-retail-0095 or landmarks-regression-retail-0009"));
        }
        const std::string places = find_places(lib.data());
        add("places (GPS to town)", !places.empty(), places.empty() ? platform::native("no models/places.tsv: pictures keep their GPS position without a place name") : places);
    } catch (const std::exception& e) { add("AI", false, e.what()); }
    emit(Value::object({{"ok", all}, {"checks", checks}}), t);
    return all ? 0 : 1;
}

struct Command { const char* name; const char* summary; const char* usage; };
const Command kCommands[] = {
    {"scan", "scan folders into the catalogue (only new and changed files; a content already catalogued, in any folder, is not looked at again; Ctrl+C stops, scan again to go on)", "kairophoto scan <folder>... [--threads N] [--force] [--retry-errors] [--no-ai] [--quiet] [--json]\n"
              "  --retry-errors: the files that could not be read are tried again (without it: only when the decoders or ffmpeg changed since that folder's last scan)"},
    {"status", "what the catalogue holds: counts, groups, flags, the trash folder", "kairophoto status [--json]"},
    {"ai", "look at the pictures with neural networks (faces, people, landscape, document, food, pet; search); scan does it too",
     "kairophoto ai [--threads N] [--device CPU|GPU|NPU|AUTO|CUDA] [--quiet] [--json]"},
    {"search", "find pictures by what they show, in Chinese or English", "kairophoto search <text> [--limit 30] [--category ...] [--kind photo|video] [--from DATE] [--to DATE] [--json]"},
    {"query", "list files", "kairophoto query [--category photo|video|screenshot|selfie|people|landscape|document|food|pet|saved] [--kind photo|video]\n"
                           "                 [--flag blurry|dark|overexposed|tiny|short_video|no_date|no_camera|people|landscape|document|food|pet]\n"
                           "                 [--suggest] [--grouped] [--group ID] [--event ID] [--person ID] [--place NAME] [--country US]"
                           "                 [--q TEXT] [--from 2024-01-01] [--to 2025-01-01]\n"
                           "                 [--sort taken|oldest|size|path|group] [--status ok|trashed|missing|error|all] [--limit N] [--offset N] [--json]"},
    {"dupes", "duplicate groups (exact copies, near duplicates) and the one to keep in each", "kairophoto dupes [--kind exact|similar] [--limit N] [--offset N] [--json]"},
    {"events", "events: pictures taken close together in time and place (an outing, a trip day)", "kairophoto events [--min 3] [--limit N] [--offset N] [--json]"},
    {"people", "persons: the faces sorted by who they are (name, merge, hide them)",
     "kairophoto people [--min 2] [--hidden] | people name <id> <name> | people merge <id> <into-id> | people hide|show <id> | people not <face-id> [--json]"},
    {"places", "where the pictures were taken (from their GPS position, offline), most pictures first", "kairophoto places [--limit 100] [--json]"},
    {"films", "the journey films that the web page keeps, and their endings (the page's program has to be running: kairophoto serve)",
     "kairophoto films [--json]                       the films: id, state, title, stops, ending, can_end\n"
     "kairophoto films make [--years 5] [--all] [...]  one more, with the choices of `kairophoto journey` [--wait]\n"
     "kairophoto films facts ID [--style poetic|plain|playful|family|newyear]   what its way adds up to, its places, and lines that say it\n"
     "kairophoto films opening ID --style globe|twist|none | --spec FILE.json [--wait]   how it begins; only that is made. twist: around the world, which turns out to be one country (only when it is so)\n"
     "kairophoto films closing ID --style globe|none | --spec FILE.json [--wait]   the map folds back into the globe, after the ending\n"
     "kairophoto films ending ID --text TEXT [--template ID] [--wait]   another ending; only the last part is made again. --style: one chosen here; --none: numbers only\n"
     "kairophoto films preview ID --opening STYLE | --closing globe | --opening-spec FILE | --closing-spec FILE [--at SECONDS] --o FILE.jpg   a picture of a moment of it; changes nothing\n"
     "kairophoto films preview ID [--text TEXT] [--template ID] [--size 1920x1080] [--at SECONDS] --o FILE.jpg   a picture of an ending; changes nothing\n"
     "kairophoto films templates                       how an ending can look, and the folder for one's own\n"
     "kairophoto films remake|stop|go-on ID, rename ID --title TEXT\n"
     "  --port: the page's, when it is not 8642. Films are deleted on the page"},
    {"card", "one photo as a small poster to share, in one of 30 templates (JPEG without metadata; KairoFrame draws it)",
     "kairophoto card <id> [--template ID] [--caption TEXT] [--lang zh|tw|ja|en] [--no-place] [--o FILE.jpg] [--json]\n"
     "kairophoto card --list [--json]        the templates\n"
     "kairophoto card <id> --info [--json]   what they draw from: place, date, camera, scenes, lines\n"
     "  without --template: the one that suits the photo best. --no-place: no place, no date"},
    {"poster", "one photo as a Happy New Year poster to share (JPEG without metadata; KairoFrame draws it)",
     "kairophoto poster <id> [--template night|red|palette|polaroid|blank|window] [--caption TEXT] [--lang zh|tw|ja|en] [--year 2027] [--no-place] [--no-brand] [--o FILE.jpg] [--json]\n"
     "kairophoto poster <id> --prepare [--json]\n"
     "  --template: a frame with the photo whole and the words below it (night by default); window: the year across the photo's edge\n"
     "  --caption: the line under \"Happy New Year\" (without it: one that suits what the photo shows); --no-place: without the town and the month\n"
     "  --prepare: makes no poster; a reduced copy of the photo without metadata, and its time and place, to write a caption from"},
    {"journey", "the journey film: the trips of the last years on an animated map (KairoFrame renders it)",
     "kairophoto journey [--years 5 | --months 6 | --from 2021-03 --to 2026-08] [--all] [--min 10] [--max N] [--show-home] [--with-people] [--json]\n"
     "                   [--video film.mp4 | --project DIR] [--lang zh|tw|ja|en] [--size 1080x1920] [--seconds N] [--no-photos] [--no-brand]\n"
     "                   [--opening globe|twist|none] [--closing globe|none] [--stops FILE (written by journey --json)]\n"
     "                   [--ending TEXT|none] [--ending-style poetic|plain|playful|family|newyear] [--ending-template star|letter|credits|numbers|newyear|ID]; --endings: the lines to choose from\n"
     "                   [--music ID|FILE|list] [--no-sounds] [--photo-seconds 3]\n"
     "  without --video: the stops only. --years / --months: the last N years or months up to today;\n"
     "  --from/--to: whole months (2021-03) or years (2021), both included; without --to: up to this month\n"
     "  --min: pictures a stop needs; --max: stops at most (default 16 for 5 years, 24 for 10; whole trips, every year's largest first, then by size)\n"
     "  --show-home: where you live (each year, the place of most days with pictures) is left out unless this is given\n"
     "  --with-people: photos of the stops may show people (without it: only photos with no face and no person found)\n"
     "  --video: renders the film (and a picture of its end, .png beside it) with KairoFrame; --project: only writes its folder\n"
     "  --music ID|FILE: music under the film (--music list: the music that comes with kairophoto, CC0); --no-sounds: no\n"
     "  whoosh and pop; --photo-seconds: how long the photos stay at each stop (1 to 15)"},
    {"explain", "why a file has its category, flags and suggestion", "kairophoto explain <id> [--json]"},
    {"trash", "move files to the trash folder (their path below the scanned folder is kept)", "kairophoto trash <id>... | --suggested | --copies [--dry-run] [--yes] [--json]\n"
              "  --copies: every extra exact copy, each compared byte for byte with the copy kept before it moves"},
    {"restore", "move files back from the trash folder", "kairophoto restore <id>... [--dry-run] [--json]"},
    {"empty-trash", "delete what is in the trash for good: copies of files still kept (each checked), or --all",
     "kairophoto empty-trash [--all] [--dry-run] [--yes] [--json]"},
    {"config", "settings: the trash folder, the AI's device", "kairophoto config trash <folder> | config device CPU|GPU|NPU|AUTO|CUDA|default | config show [--json]"},
    {"serve", "the web page on this network (the address it prints carries the access token)", "kairophoto serve [--port 8642] [--host 0.0.0.0] [--no-token]\n"
              "  --no-token: no access token in the address; anyone on this network can open the page and move files to the trash"},
    {"doctor", "check what this machine has: catalogue, trash folder, ffmpeg", "kairophoto doctor [--json]"},
    {"errors", "where things went wrong: files that cannot be read, files gone, AI failures, the log; by cause, with what to do",
     "kairophoto errors [--since 7d|12h|all] [--limit 3] [--json]\n  --since: how far back in the log; --limit: examples shown for each cause"},
};

int help() {
    std::printf("kairophoto - scan photo and video folders, find duplicates, screenshots, selfies and poor pictures, browse them on a web page.\n"
                "The files are never changed; only `trash` (or the page) moves files, to the trash folder, and `restore` moves them back;\n"
                "`empty-trash` deletes what is in the trash for good.\n\nCommands:\n");
    for (auto& c : kCommands) std::printf("  %-11s %s\n", c.name, c.summary);
    std::printf("\nEvery command takes --json (one JSON document on stdout) and --data <folder> (the catalogue; default %s).\n"
                "Exit codes: 0 done, 1 failed, 2 wrong usage. `kairophoto <command> --help` shows its options.\n", platform::data_dir().c_str());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2 || !strcmp(argv[1], "--help") || !strcmp(argv[1], "-h") || !strcmp(argv[1], "help")) return help();
    for (int i = 2; i < argc; i++) if (!strcmp(argv[i], "--json")) g_json = true;
    const Command* cmd = nullptr;
    for (auto& c : kCommands) if (!strcmp(c.name, argv[1])) cmd = &c;
    auto fail = [&](int code, const std::string& kind, const std::string& msg, const std::string& hint) {
        if (g_json) {
            Value e = Value::object({{"code", kind}, {"message", msg}});
            if (!hint.empty()) e.set("hint", hint);
            std::printf("%s\n", Value::object({{"ok", false}, {"error", e}}).dump(2).c_str());
        } else std::fprintf(stderr, "kairophoto: %s\n%s%s", msg.c_str(), hint.empty() ? "" : "  ", hint.empty() ? "" : (hint + "\n").c_str());
        return code;
    };
    if (!cmd) return fail(2, "unknown_command", std::string("unknown command \"") + argv[1] + "\"", "kairophoto --help lists them");
    for (int i = 2; i < argc; i++) if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) { std::printf("%s\n", cmd->usage); return 0; }
    try {
        const std::string n = cmd->name;
        if (n == "scan") return cmd_scan(argc, argv);
        if (n == "status") return cmd_status(argc, argv);
        if (n == "ai") return cmd_ai(argc, argv);
        if (n == "search") return cmd_search(argc, argv);
        if (n == "query") return cmd_query(argc, argv);
        if (n == "dupes") return cmd_dupes(argc, argv);
        if (n == "explain") return cmd_explain(argc, argv);
        if (n == "events") return cmd_events(argc, argv);
        if (n == "places") return cmd_places(argc, argv);
        if (n == "journey") return cmd_journey(argc, argv);
        if (n == "films") return cmd_films(argc, argv);
        if (n == "card") return cmd_card(argc, argv);
        if (n == "poster") return cmd_poster(argc, argv);
        if (n == "people") return cmd_people(argc, argv);
        if (n == "trash") return cmd_trash(argc, argv, true);
        if (n == "restore") return cmd_trash(argc, argv, false);
        if (n == "empty-trash") return cmd_empty_trash(argc, argv);
        if (n == "config") return cmd_config(argc, argv);
        if (n == "serve") return cmd_serve(argc, argv);
        if (n == "doctor") return cmd_doctor(argc, argv);
        if (n == "errors") return cmd_errors(argc, argv);
    } catch (const Usage& e) { return fail(2, "usage", e.what(), cmd->usage); }
    catch (const std::exception& e) { return fail(1, "failed", e.what(), ""); }
    return 0;
}
