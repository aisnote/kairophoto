// films.cpp — see films.hpp.
#include "core/films.hpp"
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <regex>
#include <stdexcept>
#include <vector>
#include "core/lang.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;
namespace fs = std::filesystem;

namespace {
fs::path path_of(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }
bool replace_file(const std::string& from, const std::string& to) {
    // the old film may be open for a moment: someone is watching it
    for (int i = 0; i < 50; i++) {
        std::error_code ec;
        fs::rename(path_of(from), path_of(to), ec);
        if (!ec) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    return false;
}
// a folder with all in it; what was just ended may hold its files for a moment yet
void clear_folder(const std::string& dir) {
    for (int i = 0; i < 25; i++) {
        std::error_code ec;
        fs::remove_all(path_of(dir), ec);
        if (!fs::exists(path_of(dir), ec)) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
}
JourneyFilm film_options(const Value& b) {
    JourneyFilm f;
    f.lang = lang_or_zh(b["lang"].str());
    const std::string size = b["size"].str("1080x1920");
    if (size != "1080x1920" && size != "1080x1080" && size != "1920x1080") throw std::runtime_error("size: 1080x1920, 1080x1080 or 1920x1080");
    std::sscanf(size.c_str(), "%dx%d", &f.width, &f.height);
    f.photos = b["photos"].boolean(true);
    f.sounds = b["sounds"].boolean(true);
    f.photo_seconds = std::clamp(b["photo_seconds"].num(3), 1.0, 15.0);
    // how it opens and closes: "" (a film from before there were any): not at all
    f.opening = b["opening"].str(); f.closing = b["closing"].str();
    if (!f.opening.empty() && f.opening != "none" && f.opening != "own" && std::find(std::begin(kOpenings), std::end(kOpenings), f.opening) == std::end(kOpenings)) throw std::runtime_error("opening: globe, twist or none");
    if (!f.closing.empty() && f.closing != "none" && f.closing != "own" && f.closing != "globe") throw std::runtime_error("closing: globe or none");
    if (f.opening == "none") f.opening.clear();
    if (f.closing == "none") f.closing.clear();
    if (f.opening == "own") { f.opening_own = own_bookend(b["opening_own"], false); if (f.opening_own.is_null()) throw std::runtime_error("opening_own is missing"); }
    if (f.closing == "own") { f.closing_own = own_bookend(b["closing_own"], true); if (f.closing_own.is_null()) throw std::runtime_error("closing_own is missing"); }
    return f;
}
// the ending: {text, style, template, off}; a text of one's own, else one that suits the way (the film's number chooses
// among the best, so that it is the same when the film goes on after a stop)
void set_ending(JourneyFilm& f, const Value& e, const Value& j, const std::string& id) {
    f.ending.clear();
    if (e.is_null() || e["off"].boolean()) return;
    f.ending_template = e["template"].str("star");
    f.ending = e["text"].str();
    if (!f.ending.empty()) return;
    const auto lines = journey_endings(journey_facts(j), f.lang, e["style"].str());
    unsigned h = 7;
    for (char c : id) h = h * 31 + static_cast<unsigned char>(c);
    if (!lines.empty()) f.ending = lines[h % std::min<size_t>(3, lines.size())];
}
// UTF-8 cut to at most n bytes, between characters
std::string cut_text(std::string s, size_t n) {
    if (s.size() > n) { while (n && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) n--; s.resize(n); }
    return s;
}
Value clean_ending(Library& lib, const Value& e) {
    const std::string look = e["template"].str().empty() ? "star" : e["template"].str();
    if (!known_ending(lib, look)) throw std::runtime_error("no ending template \"" + look.substr(0, 60) + "\"");
    return Value::object({{"text", cut_text(e["text"].str(), 600)}, {"style", e["style"].str()}, {"template", look}, {"off", e["off"].boolean()}});
}
}  // namespace

JourneyOptions journey_options(const Value& b) {
    JourneyOptions o;
    o.months = int(std::clamp<int64_t>(b.has("months") ? b["months"].integer(60) : b["years"].integer(5) * 12, 1, 600));
    o.from = b["from"].str();          // "2021-03": whole months, from .. to (empty: up to this month)
    o.to = b["to"].str();
    o.all = b["all"].boolean();
    o.min_photos = int(std::clamp<int64_t>(b["min"].integer(o.all ? 1 : 10), 1, 100000));
    o.max_stops = int(std::clamp<int64_t>(b["max"].integer(0), 0, 60));
    o.hide_home = !b["show_home"].boolean();
    o.no_people = !b["with_people"].boolean();
    return o;
}

FilmStore::FilmStore(Library& lib, const Tools& tools, std::function<std::string(const std::string&)> music_file)
    : lib_(lib), tools_(tools), music_file_(std::move(music_file)), dir_(lib.data() + platform::native("/journey/")) {
    platform::make_dirs(dir_);
    static const std::regex old_name(R"(journey-(\d{4}-\d\d)-\d\d-(\d{4}-\d\d)-\d\d-(\d+x\d+))");
    std::error_code ec;
    for (auto& e : fs::directory_iterator(path_of(dir_), ec)) {
        const std::u8string n8 = e.path().filename().u8string();
        const std::string name(n8.begin(), n8.end());
        if (name.compare(0, 8, "journey-") != 0) continue;
        const std::string id = name.substr(0, name.find_last_of('.')), ext = name.size() > id.size() ? name.substr(id.size()) : "";
        if (ext == ".json") {
            std::string text, err;
            try { if (platform::read_file(at(id, ".json"), text, err)) films_[id] = Value::parse(text); } catch (const std::exception& x) { lib.log("films", id, x.what()); }
        } else if (ext == ".mp4" && !films_.count(id) && !platform::exists(at(id, ".json"))) {
            // a film from before there were records: what its name says
            std::smatch m;
            if (!std::regex_match(id, m, old_name)) continue;
            uint64_t size = 0;
            int64_t mtime = 0;
            platform::stat_file(at(id, ".mp4"), size, mtime);
            films_[id] = Value::object({{"id", id}, {"state", "done"}, {"created_ms", mtime}, {"finished_ms", mtime},
                                        {"options", Value::object({{"from", m[1].str()}, {"to", m[2].str()}, {"size", m[3].str()}})}});
        }
    }
    // parts of a film that is no longer there
    static const std::regex new_name(R"(journey-\d{8}-\d{6}-\d+)");
    for (auto& e : fs::directory_iterator(path_of(dir_), ec)) {
        const std::u8string n8 = e.path().filename().u8string();
        const std::string name(n8.begin(), n8.end());
        if (e.is_directory(ec) && std::regex_match(name, new_name) && !films_.count(name)) fs::remove_all(e.path(), ec);
    }
    // what was being made when the program ended: again, from the parts that are there
    for (auto& [id, f] : films_) if (f["state"].str() == "making") { f.set("state", "queued"); save(id); }
    th_ = std::thread([this] { work(); });
}

FilmStore::~FilmStore() {
    { std::lock_guard<std::mutex> l(mu_); quit_ = true; stop_ = true; }
    cv_.notify_all();
    if (th_.joinable()) th_.join();
}

void FilmStore::save(const std::string& id) {
    const std::string text = films_[id].dump();
    std::string err;
    if (!platform::write_file_atomic(at(id, ".json"), text.data(), text.size(), err)) lib_.log("films", id, "the record could not be written: " + err);
}

Value FilmStore::shown(const std::string& id) {
    Value v = films_[id];
    uint64_t size = 0;
    int64_t mtime = 0;
    if (platform::stat_file(at(id, ".mp4"), size, mtime)) {
        v.set("bytes", int64_t(size));
        const std::string ver = "?v=" + std::to_string(mtime);
        v.set("video", "/journey/" + id + ".mp4" + ver);
        v.set("poster", "/journey/" + id + ".png" + ver);
        v.set("thumb", "/journey/" + id + ".jpg" + ver);       // small, for the page (the PNG when there is none)
    }
    v.set("now_ms", platform::now_ms());
    v.set("can_end", v.has("video") && platform::exists(at(id, ".journey")));       // its ending can be changed alone
    return v;
}

Value FilmStore::list() {
    std::lock_guard<std::mutex> l(mu_);
    std::vector<std::string> ids;
    for (auto& [id, f] : films_) ids.push_back(id);
    std::sort(ids.begin(), ids.end(), [&](const std::string& a, const std::string& b) { return films_[a]["created_ms"].integer() > films_[b]["created_ms"].integer(); });
    Value out = Value::array();
    for (auto& id : ids) out.push(shown(id));
    return out;
}
int64_t FilmStore::count() { std::lock_guard<std::mutex> l(mu_); return int64_t(films_.size()); }

Value FilmStore::get(const std::string& id) {
    std::lock_guard<std::mutex> l(mu_);
    if (!films_.count(id)) return Value();
    Value v = shown(id);
    std::string text, err;
    if (platform::read_file(at(id, ".places"), text, err)) try { v.set("places", Value::parse(text)); } catch (...) {}
    return v;
}

Value FilmStore::add(const Value& options) {
    journey_options(options);
    film_options(options);                             // throws on a wrong one
    std::lock_guard<std::mutex> l(mu_);
    std::tm t{};
    const int64_t now = platform::now_ms();
    platform::local_tm(now / 1000, t);
    char name[64];
    std::string id;
    for (int n = 0; id.empty() || films_.count(id); n++) {
        std::snprintf(name, sizeof name, "journey-%04d%02d%02d-%02d%02d%02d-%d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, n);
        id = name;
    }
    Value o = Value::object();
    for (const char* k : {"months", "from", "to", "all", "min", "max", "show_home", "with_people", "lang", "size", "photos", "photo_seconds", "music", "sounds", "opening", "closing", "opening_own", "closing_own"}) if (options.has(k)) o.set(k, options[k]);
    if (options.has("ending")) o.set("ending", clean_ending(lib_, options["ending"]));
    films_[id] = Value::object({{"id", id}, {"options", o}, {"state", "queued"}, {"created_ms", now}, {"queued_ms", now}});
    save(id);
    cv_.notify_all();
    return shown(id);
}

void FilmStore::remove_files(const std::string& id) {
    for (const char* e : {".mp4", ".png", ".jpg", ".places", ".journey", ".new.mp4", ".new.png", ".new.jpg", ".json"}) platform::remove_file(at(id, e));
    clear_folder(at(id));
}

Value FilmStore::journey_of(const std::string& id) {
    std::string text, err;
    if (!platform::read_file(at(id, ".journey"), text, err)) return Value();
    try { return Value::parse(text); } catch (...) { return Value(); }
}

Value FilmStore::endings(const std::string& id, const std::string& style) {
    Value options;
    { std::lock_guard<std::mutex> l(mu_); if (films_.count(id)) options = films_[id]["options"]; }
    const Value j = journey_of(id);
    if (j.is_null()) throw std::runtime_error("the stops of this film were not kept: make it again first");
    const Value facts = journey_facts(j);
    Value lines = Value::array();
    for (auto& x : journey_endings(facts, lang_or_zh(options["lang"].str()), style)) lines.push(x);
    return Value::object({{"facts", facts}, {"lines", lines}});
}

Value FilmStore::bookends(const std::string& id) {
    Value options, ending;
    { std::lock_guard<std::mutex> l(mu_); if (films_.count(id)) { options = films_[id]["options"]; ending = films_[id]["ending"]; } }
    const Value j = journey_of(id);
    if (j.is_null()) throw std::runtime_error("the stops of this film were not kept: make it again first");
    const std::string lang = lang_or_zh(options["lang"].str());
    const bool ny = ending["template"].str() == "newyear" && !ending["text"].str().empty();
    Value list = Value::array();
    const Value oo = options["opening_own"], co = options["closing_own"];
    auto both = [&](const std::string& s) {
        Value v = Value::object({{"style", s}, {"opening", journey_opening(j, lang, s, oo)}, {"closing", journey_closing(j, lang, s, ny, true, oo)}});
        if (!co.is_null()) v.set("closing_own", journey_closing(j, lang, s, ny, true, oo, co));
        return v;
    };
    for (auto& s : journey_openings(j, lang)) list.push(both(s));
    if (!oo.is_null()) list.push(both("own"));
    Value none = both("");
    auto now = [&](const char* k) { const std::string s = options[k].str(); return s.empty() ? std::string("none") : s; };
    return Value::object({{"styles", list}, {"closing", none["closing"]}, {"closing_own", none["closing_own"]}, {"now", Value::object({{"opening", now("opening")}, {"closing", now("closing")}})}});
}

std::string FilmStore::ending_file(const std::string& id, const std::string& name) {
    Value options, ending;
    { std::lock_guard<std::mutex> l(mu_); if (!films_.count(id)) return ""; options = films_[id]["options"]; ending = films_[id]["ending"]; }
    if (name == "world.js") return world_js(lib_);
    JourneyFilm film = film_options(options);
    if (name == "index.html") return ending_page(lib_, film);
    const Value j = journey_of(id);
    if (j.is_null()) return "";
    film.ending = ending["text"].str(" ");
    if (film.ending.empty()) film.ending = " ";
    film.ending_template = ending["template"].str("star");
    return ending_data(j, film);
}

Value FilmStore::act(const std::string& id, const std::string& action, const Value& body) {
    std::unique_lock<std::mutex> l(mu_);
    if (!films_.count(id)) throw std::runtime_error("no such film");
    Value& f = films_[id];
    const std::string state = f["state"].str();
    const bool busy = state == "making" || state == "queued";
    if (action == "rename") {
        f.set("title", cut_text(body["title"].str(), 200));
    } else if (action == "stop") {
        if (current_ == id) stop_ = true;              // make() sets the state
        if (state == "queued") f.set("state", "stopped");
    } else if (action == "ending") {
        if (busy) throw std::runtime_error("the film is being made");
        if (!platform::exists(at(id, ".mp4")) || !platform::exists(at(id, ".journey"))) throw std::runtime_error("the stops of this film were not kept: make it again first");
        const Value e = clean_ending(lib_, body);
        clear_folder(at(id));
        Value o = f["options"];
        o.set("ending", e);
        f.set("options", o); f.set("job", "ending"); f.set("new_ending", true);
        f.set("state", "queued"); f.set("error", ""); f.set("queued_ms", platform::now_ms());
        cv_.notify_all();
    } else if (action == "bookends") {                 // {opening, closing}: another opening or closing, all else as it is
        if (busy) throw std::runtime_error("the film is being made");
        if (!platform::exists(at(id, ".mp4")) || !platform::exists(at(id, ".journey"))) throw std::runtime_error("the stops of this film were not kept: make it again first");
        Value o = f["options"];
        for (const char* k : {"opening", "closing"}) if (body.has(k)) o.set(k, body[k].str());
        if (body.has("opening_own")) o.set("opening_own", own_bookend(body["opening_own"], false));
        if (body.has("closing_own")) o.set("closing_own", own_bookend(body["closing_own"], true));
        const JourneyFilm film = film_options(o);      // throws on a wrong one
        const auto can = journey_openings(journey_of(id), film.lang);
        if (!film.opening.empty() && film.opening != "own" && std::find(can.begin(), can.end(), film.opening) == can.end())
            throw std::runtime_error(say(film.lang, "这部影片走过不止一个国家，这个开场不适合它。", "This opening does not suit the film: its stops are not all in one country.", "このオープニングは、一つの国だけを巡った動画向けです。"));
        clear_folder(at(id));
        f.set("options", o); f.set("job", "bookends");
        f.set("state", "queued"); f.set("error", ""); f.set("queued_ms", platform::now_ms());
        cv_.notify_all();
    } else if (action == "go_on" || action == "remake") {
        if (busy) return shown(id);
        if (action == "remake") { clear_folder(at(id)); f.set("job", ""); }
        f.set("state", "queued"); f.set("error", ""); f.set("queued_ms", platform::now_ms());
        cv_.notify_all();
    } else if (action == "delete") {
        if (current_ == id) { stop_ = true; cv_.wait(l, [&] { return current_ != id; }); }
        remove_files(id);
        if (platform::exists(at(id, ".mp4"))) throw std::runtime_error("the film's file could not be deleted: it is in use");
        films_.erase(id);
        return Value::object({{"ok", true}, {"id", id}, {"deleted", true}});
    } else {
        throw std::runtime_error("action: ending, bookends, stop, go_on, remake, rename or delete");
    }
    save(id);
    return shown(id);
}

void FilmStore::work() {
    for (;;) {
        std::string id;
        {
            std::unique_lock<std::mutex> l(mu_);
            auto next = [&] {
                std::string first;
                for (auto& [k, f] : films_)
                    if (f["state"].str() == "queued" && (first.empty() || f["queued_ms"].integer() < films_[first]["queued_ms"].integer())) first = k;
                return first;
            };
            cv_.wait(l, [&] { return quit_ || !(id = next()).empty(); });
            if (quit_) return;
            current_ = id;
            stop_ = false;
            Value& f = films_[id];
            f.set("state", "making"); f.set("stage", "choosing"); f.set("error", ""); f.set("started_ms", platform::now_ms());
            f.set("part", 0); f.set("parts", 0); f.set("made_s", 0);
            save(id);
        }
        make(id);
        { std::lock_guard<std::mutex> l(mu_); current_.clear(); }
        cv_.notify_all();
    }
}

void FilmStore::make(const std::string& id) {
    std::string err;
    bool done = false;
    double seconds = 0;
    Value j, options;
    bool end_only = false;                             // the film stays, but for how it opens, ends or closes
    FilmBefore before;
    {
        std::lock_guard<std::mutex> l(mu_);
        const Value& f = films_[id];
        options = f["options"];
        const std::string job = f["job"].str();
        end_only = (job == "ending" || job == "bookends") && platform::exists(at(id, ".mp4"));
        const Value was = f["bookends"];               // what the film has: {opening, opening_s, closing, closing_s}
        auto want = [&](const char* k) { const std::string s = options[k].str(); return s == "none" ? std::string() : s; };
        before.file = at(id, ".mp4");
        before.opening = was["opening_s"].num(); before.closing = was["closing_s"].num();
        before.new_ending = f["new_ending"].boolean();
        auto words = [&](const char* k) { return want(k) == "own" ? options[std::string(k) + "_own"].dump() : std::string(); };
        before.new_opening = want("opening") != was["opening"].str() || words("opening") != was["opening_words"].str();
        before.new_closing = before.new_opening || before.new_ending || want("closing") != was["closing"].str() || words("closing") != was["closing_words"].str();      // it looks back to both
    }
    auto set = [&](std::initializer_list<std::pair<const char*, Value>> what) { std::lock_guard<std::mutex> l(mu_); for (auto& [k, v] : what) films_[id].set(k, v); };
    try {
        const std::string work = at(id);
        if (!platform::make_dirs(work)) throw std::runtime_error("cannot make the folder " + work);
        JourneyFilm film = film_options(options);
        const std::string music = options["music"].str();
        if (!music.empty() && (film.music = music_file_(music)).empty())
            throw std::runtime_error(say(film.lang, "这台电脑上没有这首音乐。", "That music is not on this computer.", "このパソコンにその曲はありません。"));
        if (find_kairoframe().empty())
            throw std::runtime_error(say(film.lang, "这台电脑还没有安装 KairoFrame（用它生成视频）：https://github.com/aisnote/kairoframe",
                                         "KairoFrame is not installed on this computer: it makes the film (https://github.com/aisnote/kairoframe)",
                                         "このパソコンには KairoFrame がありません（動画の作成に使います）：https://github.com/aisnote/kairoframe"));
        // the stops and their photos: chosen once, then kept with the parts (so that they stay parts of one film)
        const std::string plan = work + platform::native("/journey.json");
        std::string text;
        if (end_only && !(j = journey_of(id)).is_null()) {}
        else if (platform::exists(plan) && platform::read_file(plan, text, err)) j = Value::parse(text);
        else {
            JourneyOptions o = journey_options(options);
            o.stop = &stop_;
            if (!film.photos) o.picks = 0;
            o.progress = [&](int n, int all) { set({{"part", n}, {"parts", all}}); };
            j = journey(lib_, o);
            if (!stop_) {
                if (!j["stops"].size()) throw std::runtime_error(say(film.lang, "这段时间里没有找到照片足够多的旅行。", "No trips with enough pictures in this time.", "この期間に、写真が十分にある旅は見つかりませんでした。"));
                text = j.dump();
                if (!platform::write_file_atomic(plan, text.data(), text.size(), err)) throw std::runtime_error("cannot write " + plan + ": " + err);
            }
        }
        if (!stop_) {
            set_ending(film, options["ending"], j, id);
            // a look of one's own: tried first. One that fails leaves a film that is there as it is; a new film gets the star map
            bool own = !film.ending.empty();
            for (auto& e : kEndings) if (e.id == film.ending_template) own = false;
            if (own && !ending_picture(lib_, j, film, 7, "", err) && !stop_) {
                lib_.log("films", id, err);
                set({{"bad_look", film.ending_template}});
                if (end_only) {                          // nothing was touched: the film, and what is known of its ending, as before
                    std::lock_guard<std::mutex> l(mu_);
                    Value& f = films_[id];
                    const Value was = f["ending"];
                    options.set("ending", was.is_null() ? Value::object({{"off", true}}) : was);
                    f.set("options", options); f.set("job", ""); f.set("new_ending", false); f.set("state", "done"); f.set("stage", "");
                    save(id);
                    std::error_code ec;
                    fs::remove_all(path_of(work), ec);
                    return;
                }
                film.ending_template = "star";
            } else if (!stop_) set({{"bad_look", ""}});
            err.clear();
            Value places = Value::array();
            for (auto& s : j["stops"].items()) places.push(Value::object({{"place", s["place"]}, {"place_en", s["place_en"]}, {"start", s["start"]}, {"pictures", s["pictures"]}}));
            text = places.dump();
            platform::write_file_atomic(at(id, ".places"), text.data(), text.size(), err);
            set({{"stage", "rendering"}, {"part", 0}, {"parts", 0}, {"stops", int64_t(j["stops"].size())}, {"cities", j["cities"]}, {"countries", j["countries"]}, {"years_text", j["years_text"]},
                 {"no_people", j["no_people"]}, {"persons_checked", j["persons_checked"]}, {"render_ms", platform::now_ms()}});
            err.clear();
            done = make_film(lib_, j, film, tools_, work, at(id, ".new.mp4"), at(id, ".new.png"), [&](const FilmProgress& p) {
                set({{"stage", p.sound ? "sound" : "rendering"}, {"part", p.part}, {"parts", p.parts}, {"made_s", p.made}, {"new_s", p.fresh}, {"seconds", p.seconds}});
            }, &stop_, seconds, err, end_only ? &before : nullptr);
            if (done) {
                text = j.dump();
                platform::write_file_atomic(at(id, ".journey"), text.data(), text.size(), err);
                err.clear();
                set({{"new_ending", false}, {"bookends", Value::object({{"opening", film.opening}, {"opening_s", film.opening.empty() ? 0.0 : kOpeningSeconds}, {"closing", film.closing}, {"closing_s", film.closing.empty() ? 0.0 : kClosingSeconds},
                                                              {"opening_words", film.opening == "own" ? options["opening_own"].dump() : ""}, {"closing_words", film.closing == "own" ? options["closing_own"].dump() : ""}})}});
                set({{"ending", film.ending.empty() ? Value() : Value::object({{"text", film.ending}, {"template", film.ending_template}, {"style", options["ending"]["style"]}})}});
                for (const char* e : {".png", ".jpg"}) if (platform::exists(at(id, std::string(".new") + e))) replace_file(at(id, std::string(".new") + e), at(id, e));
                if (!replace_file(at(id, ".new.mp4"), at(id, ".mp4"))) { done = false; err = "the new film could not take the old one's place: it is in use"; }
                else { std::error_code ec; fs::remove_all(path_of(work), ec); }
            }
        }
    } catch (const std::exception& e) { err = e.what(); }
    if (!done && !stop_) lib_.log("films", id, err);
    std::lock_guard<std::mutex> l(mu_);
    Value& f = films_[id];
    if (done) { f.set("job", ""); f.set("state", "done"); f.set("seconds", seconds); f.set("error", ""); }
    else if (stop_) f.set("state", quit_ ? "making" : "stopped");      // quit: goes on at the next start
    else { f.set("state", "failed"); f.set("error", err); }
    f.set("stage", "");
    f.set("finished_ms", platform::now_ms());
    save(id);
}

}  // namespace kp
