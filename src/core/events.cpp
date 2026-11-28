// events.cpp — where each picture was taken (from its GPS position, offline) and the events: pictures taken close
// together, one outing, one trip day, one party. Run after every regroup; with 100 000 files well under a second.
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <functional>
#include <map>
#include "core/library.hpp"
#include "core/places.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;

void Library::assign_places_unlocked() {
    // places named by an older version: named again (only once the table of places is there to name them)
    const bool renaming = setting_unlocked("places_version") != std::to_string(kPlacesVersion);
    std::vector<std::tuple<int64_t, double, double>> todo;
    {
        auto s = db_->prepare(renaming ? "SELECT id, lat, lon FROM files WHERE lat IS NOT NULL"
                                       : "SELECT id, lat, lon FROM files WHERE lat IS NOT NULL AND place IS NULL");
        while (s.step()) todo.emplace_back(s.i64(0), s.f64(1), s.f64(2));
    }
    if (todo.empty()) {
        if (renaming) db_->prepare("INSERT INTO meta(key,value) VALUES('places_version',?) ON CONFLICT(key) DO UPDATE SET value=excluded.value")
                          .bind(1, std::to_string(kPlacesVersion)).run();
        return;
    }
    if (!places_tried_) {
        places_tried_ = true;
        const std::string path = find_places(data_);
        if (!path.empty()) {
            auto p = std::make_unique<Places>();
            std::string err;
            if (p->load(path, err)) places_ = std::move(p);
        }
    }
    if (!places_) return;                   // no table of places: they stay unknown (NULL), to be named once there is one
    Transaction t(*db_);
    auto u = db_->prepare("UPDATE files SET place=?, place_en=?, country=? WHERE id=?");
    for (auto& [id, lat, lon] : todo) {
        Place p;
        // 0,0 is what some phones write when they had no fix
        const bool ok = !(std::fabs(lat) < 1e-6 && std::fabs(lon) < 1e-6) && places_->nearest(lat, lon, p, 50);
        if (ok) { u.bind(1, p.label()); u.bind(2, p.label_en()); u.bind(3, p.cc); }
        else { u.bind(1, std::string()); u.bind_null(2); u.bind_null(3); }
        u.bind(4, id);
        u.run();
    }
    if (renaming) db_->prepare("INSERT INTO meta(key,value) VALUES('places_version',?) ON CONFLICT(key) DO UPDATE SET value=excluded.value")
                      .bind(1, std::to_string(kPlacesVersion)).run();
    t.commit();
}

namespace {
struct Pic {
    int64_t id, taken, cur_event;
    std::string place;
    bool video, suggest;
    double sharpness;
    uint32_t flags;
};
// a new event after this long without a picture, or after a shorter gap when the place changes
constexpr int64_t kEventGap = 6 * 3600, kEventGapNewPlace = 2 * 3600;
}  // namespace

void Library::regroup_events_unlocked() {
    // camera pictures with a real date (screenshots and saved pictures are not of an event)
    // and, in the same pass, the files that are in an event and should no longer be
    std::vector<Pic> pics;
    std::vector<int64_t> leave;
    {
        constexpr uint32_t kNotOfEvent = kNoDate | kScreenshot | kNoCamera;
        auto s = db_->prepare("SELECT id, taken, event_id, place, kind='video', suggest, sharpness, flags, status='ok' FROM files "
                              "WHERE status='ok' OR event_id IS NOT NULL ORDER BY taken, id");
        while (s.step()) {
            const uint32_t flags = uint32_t(s.i64(7));
            if (!s.i64(8) || (flags & kNotOfEvent)) { if (!s.null(2)) leave.push_back(s.i64(0)); continue; }
            pics.push_back(Pic{s.i64(0), s.i64(1), s.null(2) ? 0 : s.i64(2), s.null(3) ? std::string() : s.text(3), s.i64(4) != 0, s.i64(5) != 0, s.f64(6), flags});
        }
    }
    struct Ev { size_t from, to; };         // [from, to) in pics
    std::vector<Ev> evs;
    std::string here;                       // the event's latest known place
    for (size_t i = 0; i < pics.size(); i++) {
        const Pic& p = pics[i];
        bool split = i == 0;
        if (!split) {
            const int64_t gap = p.taken - pics[i - 1].taken;
            split = gap > kEventGap || (gap > kEventGapNewPlace && !p.place.empty() && !here.empty() && p.place != here);
        }
        if (split) { evs.push_back(Ev{i, i + 1}); here.clear(); } else evs.back().to = i + 1;
        if (!p.place.empty()) here = p.place;
    }
    // each event is known by its oldest file's id: the same event keeps its id from one scan to the next
    std::vector<int64_t> event_of(pics.size());
    struct EvRow { int64_t id, count, photos, videos, cover; std::string start, end, place, places; };
    std::vector<EvRow> rows;
    rows.reserve(evs.size());
    auto text_of = [&](int64_t taken) {
        // taken is local wall time in seconds since 1970: shown as it is
        const int64_t days = taken >= 0 ? taken / 86400 : (taken - 86399) / 86400;
        const int64_t sec = taken - days * 86400;
        // civil from days (Howard Hinnant)
        int64_t z = days + 719468;
        const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
        const int64_t doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
        const int64_t d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9, y = yoe + era * 400 + (m <= 2);
        char b[32];
        std::snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d", int(y), int(m), int(d), int(sec / 3600), int(sec / 60 % 60));
        return std::string(b);
    };
    for (auto& e : evs) {
        int64_t id = INT64_MAX, photos = 0, videos = 0, cover = 0;
        double best = -1;
        std::map<std::string, int> places;
        for (size_t i = e.from; i < e.to; i++) {
            const Pic& p = pics[i];
            id = std::min(id, p.id);
            (p.video ? videos : photos)++;
            if (!p.place.empty()) places[p.place]++;
            // the cover: the sharpest photo not suggested for deletion, a picture of people or a landscape first, a document last
            double score = p.video ? -1 : p.sharpness * (p.suggest ? 0.01 : 1) * ((p.flags & (kPeople | kLandscape)) ? 2 : (p.flags & kDocument) ? 0.3 : 1);
            if (score > best || !cover) { best = score; cover = p.id; }
        }
        std::vector<std::pair<int, std::string>> ranked;
        for (auto& [name, n] : places) ranked.push_back({-n, name});
        std::sort(ranked.begin(), ranked.end());
        Value list = Value::array();
        for (size_t k = 0; k < ranked.size() && k < 5; k++) list.push(ranked[k].second);
        rows.push_back(EvRow{id, int64_t(e.to - e.from), photos, videos, cover, text_of(pics[e.from].taken), text_of(pics[e.to - 1].taken),
                             ranked.empty() ? std::string() : ranked[0].second, list.dump()});
        for (size_t i = e.from; i < e.to; i++) event_of[i] = id;
    }
    // the events table is written again only when an event changed (most regroups change none)
    std::string digest;
    digest.reserve(rows.size() * 64);
    for (auto& r : rows)
        digest += std::to_string(r.id) + r.start + r.end + std::to_string(r.count) + "," + std::to_string(r.photos) + "," + std::to_string(r.cover) + r.places + ";";
    const std::string sum = std::to_string(std::hash<std::string>{}(digest)) + ":" + std::to_string(rows.size());
    Transaction t(*db_);
    if (sum != setting_unlocked("events_digest")) {
        db_->exec("DELETE FROM events");
        auto ins = db_->prepare("INSERT INTO events(id,start,end,count,photos,videos,place,places,cover) VALUES(?,?,?,?,?,?,?,?,?)");
        for (auto& r : rows) {
            ins.bind(1, r.id); ins.bind(2, r.start); ins.bind(3, r.end); ins.bind(4, r.count); ins.bind(5, r.photos); ins.bind(6, r.videos);
            if (r.place.empty()) ins.bind_null(7); else ins.bind(7, r.place);
            ins.bind(8, r.places); ins.bind(9, r.cover);
            ins.run();
        }
        set_setting("events_digest", sum);
    }
    auto clear = db_->prepare("UPDATE files SET event_id=NULL WHERE id=?");
    for (int64_t id : leave) { clear.bind(1, id); clear.run(); }
    auto u = db_->prepare("UPDATE files SET event_id=? WHERE id=?");
    for (size_t i = 0; i < pics.size(); i++)
        if (pics[i].cur_event != event_of[i]) { u.bind(1, event_of[i]); u.bind(2, pics[i].id); u.run(); }
    t.commit();
}

Value Library::events(int limit, int offset, int min_count) {
    std::lock_guard<std::mutex> l(mu_);
    auto c = db_->prepare("SELECT COUNT(*) FROM events WHERE count>=?");
    c.bind(1, int64_t(min_count));
    c.step();
    Value out = Value::object({{"events", c.i64(0)}});
    // each place's English name, for the page in English
    std::map<std::string, std::string> english;
    {
        auto e = db_->prepare("SELECT place, MAX(place_en) FROM files WHERE place<>'' AND place_en IS NOT NULL GROUP BY place");
        while (e.step()) english[e.text(0)] = e.text(1);
    }
    auto s = db_->prepare("SELECT id,start,end,count,photos,videos,place,places,cover FROM events WHERE count>=? ORDER BY start DESC LIMIT ? OFFSET ?");
    s.bind(1, int64_t(min_count)); s.bind(2, int64_t(limit)); s.bind(3, int64_t(offset));
    Value list = Value::array();
    while (s.step()) {
        Value e = Value::object({{"event", s.i64(0)}, {"start", s.text(1)}, {"end", s.text(2)}, {"count", s.i64(3)}, {"photos", s.i64(4)},
                                 {"videos", s.i64(5)}, {"cover", s.i64(8)}});
        if (!s.null(6)) e.set("place", s.text(6));
        try {
            Value p = Value::parse(s.text(7));
            if (p.size()) {
                e.set("places", p);
                Value en = Value::array();
                for (auto& x : p.items()) { auto it = english.find(x.str()); en.push(it != english.end() ? it->second : x.str()); }
                e.set("places_en", en);
            }
        } catch (...) {}
        list.push(e);
    }
    out.set("list", list);
    return out;
}

Value Library::places(int limit) {
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare("SELECT place, MAX(place_en), MAX(country), COUNT(*) FROM files WHERE status='ok' AND place<>'' GROUP BY place "
                          "ORDER BY COUNT(*) DESC LIMIT ?");
    s.bind(1, int64_t(limit));
    Value list = Value::array();
    while (s.step()) list.push(Value::object({{"place", s.text(0)}, {"place_en", s.text(1)}, {"country", s.text(2)}, {"count", s.i64(3)}}));
    auto n = db_->prepare("SELECT COUNT(*), SUM(place IS NULL) FROM files WHERE status='ok' AND lat IS NOT NULL");
    n.step();
    return Value::object({{"list", list}, {"with_gps", n.i64(0)}, {"unnamed", n.i64(1)}});
}

}  // namespace kp
