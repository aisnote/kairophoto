// journey.cpp — the journey film (journey.hpp): the stops of the last years from the catalogue, written as a KairoFrame
// project, rendered to MP4.
#include "core/journey.hpp"
#include "core/image.hpp"
#include "core/lang.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <fstream>
#include <filesystem>
#include <cstring>
#include <set>
#include "core/ai_pass.hpp"
#include "core/places.hpp"
#include "platform/platform.hpp"

namespace kp {
extern const char* kJourneyHtml;
extern const char* kEndingJs;
extern const char* kBookendsJs;
using json::Value;

namespace {

// days since 1970-01-01 of a civil date, and back (Howard Hinnant's algorithms)
int64_t days_from_civil(int64_t y, int m, int d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
void civil_from_days(int64_t z, int& y, int& m, int& d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    d = int(doy - (153 * mp + 2) / 5 + 1);
    m = int(mp < 10 ? mp + 3 : mp - 9);
    y = int(yoe + era * 400 + (m <= 2));
}
int64_t day_of(int64_t taken) { return taken >= 0 ? taken / 86400 : (taken - 86399) / 86400; }
std::string date_text(int64_t day) {
    int y, m, d;
    civil_from_days(day, y, m, d);
    char b[16];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d);
    return b;
}
int year_of(int64_t day) { int y, m, d; civil_from_days(day, y, m, d); return y; }
std::string month_text(int y, int m) { char b[16]; std::snprintf(b, sizeof b, "%04d.%02d", y, m); return b; }

double km_between(double lat1, double lon1, double lat2, double lon2) {
    const double r = M_PI / 180, dlat = (lat2 - lat1) * r, dlon = (lon2 - lon1) * r;
    const double a = std::sin(dlat / 2) * std::sin(dlat / 2) + std::cos(lat1 * r) * std::cos(lat2 * r) * std::sin(dlon / 2) * std::sin(dlon / 2);
    return 6371.0 * 2 * std::atan2(std::sqrt(a), std::sqrt(1 - a));
}

// pictures not of a place one went to: screenshots, saved pictures, files without a date
constexpr uint32_t kNotOfTrip = kNoDate | kScreenshot | kNoCamera;
constexpr double kHomeKm = 40;          // around where one lives: the same place (the next town is still home)
constexpr double kStopKm = 50;          // a stop: pictures within this of its middle...
constexpr int64_t kStopGap = 7 * 86400; // ...with no more than this between two of them (back within a week: one stop)
constexpr int kHomeDays = 20;           // a year's home: the place of most days with pictures, if at least this many
constexpr int64_t kTripGap = 2;         // days between two stops of one trip, at most
constexpr size_t kTripStops = 8;        // stops of one trip, at most
constexpr int kPartLooks = 30;          // ...and looks for a part without people in, when every photo of a stop has some
constexpr int kPeopleLooks = 40;        // no_people: photos of a stop the person detector looks at, at most
constexpr double kCityKm = 20;          // a stop is named after the largest city this near its middle, when there is one

struct Pic {
    int64_t id, taken, day;
    int place;
    double lat, lon, sharpness;
    uint32_t flags;
    bool suggest, video;
    bool people;        // someone may be in it: a face found, the people or selfie flag, or the AI has not looked at it
    int persons;        // people the person detector found; -1: not looked yet
    bool scenic;        // what CLIP sees is mostly a landscape or a place, not a document, a screen, a card, a thing
    bool of_people;     // ...or mostly people (shown only with with_people)
    bool safe;          // whatever it shows, it is no document, screen, card or thing: a part of it may be shown
};
// What CLIP sees (ai_labels, shares adding up to 1): a photo for the film shows a landscape or a place (or, when people
// may be shown, people), never mostly a document, a screen or a thing (a bank card, a receipt...). No labels yet: none.
void scene_of(const std::string& labels, uint32_t flags, bool& scenic, bool& of_people, bool& safe) {
    scenic = of_people = safe = false;
    if (labels.empty() || (flags & (kDocument | kScreenshot | kNoCamera | kDark | kOverexposed | kBlurry))) return;
    try {
        const Value v = Value::parse(labels);
        const double land = v["landscape"].num() + v["place"].num(), people = v["people"].num();
        if (v["document"].num() >= 0.15 || v["screen"].num() >= 0.15 || v["object"].num() >= 0.3 || v["art"].num() >= 0.3) return;
        safe = true;
        scenic = land >= 0.5;
        of_people = land + people >= 0.6;
    } catch (...) {}
}
struct PlaceSum {
    std::string name, name_en, country;
    double lat = 0, lon = 0;
    int64_t n = 0;
};
struct Stop {
    std::vector<size_t> pics;           // in pics
    double lat = 0, lon = 0;            // the middle so far
    int64_t last = 0;
};
// models/cities.tsv beside places.tsv (tools/make_places.py): the cities of 300 000 people or more, their population
// last; none when it is missing
struct City { double lat, lon; int64_t pop; Place place; };
std::vector<City> load_cities(const std::string& data) {
    std::vector<City> out;
    const std::string places = find_places(data);
    std::string text, err;
    if (places.empty() || !platform::read_file(places.substr(0, places.find_last_of("\\/")) + platform::native("/cities.tsv"), text, err)) return out;
    std::map<std::string, std::pair<std::string, std::string>> countries;
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::vector<std::string> f;
        for (size_t s = p; s <= e; ) { size_t t = text.find('\t', s); if (t == std::string::npos || t > e) t = e; f.push_back(text.substr(s, t - s)); s = t + 1; }
        p = e + 1;
        if (f.empty() || f[0].empty()) continue;
        if (f[0] == "#C" && f.size() >= 4) { countries[f[1]] = {f[2], f[3]}; continue; }
        if (f[0][0] == '#' || f.size() < 7) continue;
        City c;
        c.lat = std::atof(f[0].c_str()); c.lon = std::atof(f[1].c_str()); c.pop = std::atoll(f[6].c_str());
        c.place.name = f[2]; c.place.zh = f[3]; c.place.state = f[4]; c.place.cc = f[5];
        out.push_back(c);
    }
    for (City& c : out) {
        auto it = countries.find(c.place.cc);
        if (it != countries.end()) { c.place.country = it->second.first; c.place.country_zh = it->second.second; }
    }
    return out;
}

}  // namespace

Value journey(Library& lib, const JourneyOptions& o) {
    // the time: whole calendar years, or the last N years up to today (local time, as the pictures' times are)
    std::tm now{};
    platform::local_tm(std::time(nullptr), now);
    const int64_t today = days_from_civil(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
    int64_t from_day, to_day;           // [from_day, to_day)
    if (!o.from.empty()) {
        // "2021-03" or "2021": the first day of that month (of January); to: the day after its last (after December)
        auto month = [](const std::string& s, bool to, int& y, int& m) {
            y = 0; m = 0;
            if (std::sscanf(s.c_str(), "%d-%d", &y, &m) < 1 || y < 1900 || y > 2200) throw std::runtime_error("a month like 2021-03 or a year like 2021, not \"" + s + "\"");
            if (!m) m = to ? 12 : 1;
            if (m < 1 || m > 12) throw std::runtime_error("no month " + std::to_string(m) + " in \"" + s + "\"");
        };
        int fy, fm, ty, tm;
        month(o.from, false, fy, fm);
        if (o.to.empty()) { ty = now.tm_year + 1900; tm = now.tm_mon + 1; } else month(o.to, true, ty, tm);
        from_day = days_from_civil(fy, fm, 1);
        to_day = tm == 12 ? days_from_civil(ty + 1, 1, 1) : days_from_civil(ty, tm + 1, 1);
        if (to_day <= from_day) throw std::runtime_error("the end comes before the start");
    } else {
        if (o.months < 1 || o.months > 50 * 12) throw std::runtime_error("months: 1 to 600");
        const int at = (now.tm_year + 1900) * 12 + now.tm_mon - o.months;
        const int y = at / 12, m = at % 12 + 1;
        const int64_t first = days_from_civil(y, m, 1), next = m == 12 ? days_from_civil(y + 1, 1, 1) : days_from_civil(y, m + 1, 1);
        from_day = first + std::min<int64_t>(now.tm_mday - 1, next - first - 1);     // the same day of the month (the last, if shorter)
        to_day = today + 1;
    }

    // where one lives is worked out from a year at least (a few months alone may not show it): the pictures are read
    // from there, those before from_day only for that
    const int64_t home_from = std::min(from_day, to_day - 366);
    std::vector<Pic> pics;
    std::vector<PlaceSum> places;
    std::map<std::string, int> place_index;
    int64_t pictures = 0;
    {
        std::lock_guard<std::mutex> l(lib.lock());
        auto s = lib.db().prepare("SELECT id, taken, place, place_en, country, lat, lon, flags, suggest, sharpness, kind='video', "
                                  "ai_version IS NULL OR COALESCE(faces, 0) > 0 OR EXISTS(SELECT 1 FROM faces WHERE faces.file_id=files.id), "
                                  "COALESCE(persons, -1), COALESCE(ai_labels, '') FROM files WHERE status='ok' AND taken>=? AND taken<? ORDER BY taken, id");
        s.bind(1, home_from * 86400);
        s.bind(2, to_day * 86400);
        while (s.step()) {
            const uint32_t flags = uint32_t(s.i64(7));
            if (flags & kNotOfTrip) continue;
            if (s.i64(1) >= from_day * 86400) pictures++;
            if (s.null(2) || s.text(2).empty() || s.null(5)) continue;
            const std::string name = s.text(2);
            auto it = place_index.find(name);
            if (it == place_index.end()) {
                it = place_index.emplace(name, int(places.size())).first;
                PlaceSum p;
                p.name = name; p.name_en = s.text(3); p.country = s.text(4);
                places.push_back(p);
            }
            PlaceSum& p = places[it->second];
            p.lat += s.f64(5); p.lon += s.f64(6); p.n++;
            pics.push_back(Pic{s.i64(0), s.i64(1), day_of(s.i64(1)), it->second, s.f64(5), s.f64(6), s.f64(9), flags, s.i64(8) != 0, s.i64(10) != 0,
                                       s.i64(11) != 0 || (flags & (kPeople | kSelfie)) != 0, int(s.i64(12)), false, false, false});
            scene_of(s.text(13), flags, pics.back().scenic, pics.back().of_people, pics.back().safe);
        }
    }
    for (auto& p : places) if (p.n) { p.lat /= double(p.n); p.lon /= double(p.n); }

    // where one lives, each year: the place with the most days with pictures (at least kHomeDays); a year without one
    // takes the nearest year's
    std::map<int, std::map<int, std::set<int64_t>>> days;      // year -> place -> days
    for (auto& p : pics) days[year_of(p.day)][p.place].insert(p.day);
    std::map<int, int> home;                                     // year -> place
    for (auto& [y, by_place] : days) {
        int best = -1;
        size_t most = 0;
        for (auto& [pl, ds] : by_place) if (ds.size() > most) { most = ds.size(); best = pl; }
        if (best >= 0 && most >= size_t(kHomeDays)) home[y] = best;
    }
    auto home_of = [&](int y) -> int {
        if (home.empty()) return -1;
        auto it = home.lower_bound(y);
        if (it != home.end() && it->first == y) return it->second;
        if (it == home.end()) return std::prev(it)->second;
        if (it == home.begin()) return it->second;
        auto before = std::prev(it);
        return y - before->first <= it->first - y ? before->second : it->second;
    };

    // the stops: pictures one after the other within kStopKm of the stop's middle, no more than kStopGap apart
    std::vector<Stop> stops;
    int64_t located = 0;
    for (size_t i = 0; i < pics.size(); i++) {
        const Pic& p = pics[i];
        if (p.day < from_day) continue;             // read only to find where one lives
        located++;
        if (o.hide_home) {
            const int h = home_of(year_of(p.day));
            if (h >= 0 && km_between(p.lat, p.lon, places[h].lat, places[h].lon) < kHomeKm) continue;
        }
        Stop* cur = stops.empty() ? nullptr : &stops.back();
        if (!cur || p.taken - cur->last > kStopGap || km_between(p.lat, p.lon, cur->lat, cur->lon) > kStopKm) {
            stops.push_back(Stop{});
            cur = &stops.back();
            cur->lat = p.lat; cur->lon = p.lon;
        }
        const double n = double(cur->pics.size());
        cur->lat = (cur->lat * n + p.lat) / (n + 1);
        cur->lon = (cur->lon * n + p.lon) / (n + 1);
        cur->pics.push_back(i);
        cur->last = p.taken;
    }
    // the stops with enough pictures, each named after the largest city near its middle ("Tokyo", not the district of
    // most pictures), else after its place with the most pictures; placed at that place's middle. The same name again
    // within two weeks (a short trip elsewhere in between, too small to be a stop): one stop.
    const std::vector<City> big_cities = load_cities(lib.data());
    struct Named { Stop st; int main; std::string name, name_en, cc; };
    std::vector<Named> named;
    for (const Stop& st : stops) {
        if (int(st.pics.size()) < o.min_photos) continue;
        std::map<int, int> count;
        for (size_t i : st.pics) count[pics[i].place]++;
        int main = -1, most = 0;
        for (auto& [pl, n] : count) if (n > most) { most = n; main = pl; }
        Named n{st, main, places[main].name, places[main].name_en, places[main].country};
        const City* big = nullptr;
        for (const City& c : big_cities) if ((!big || c.pop > big->pop) && km_between(st.lat, st.lon, c.lat, c.lon) < kCityKm) big = &c;
        if (big) {
            Place p = big->place;
            if (p.state == p.name) p.state.clear();             // "Tokyo, Japan", not "Tokyo, Tokyo, Japan"
            n.name = p.label(); n.name_en = p.label_en(); n.cc = p.cc;
        }
        if (!named.empty() && named.back().name == n.name && pics[st.pics.front()].day - pics[named.back().st.pics.back()].day <= 14) {
            auto& into = named.back().st.pics;
            into.insert(into.end(), st.pics.begin(), st.pics.end());
            continue;
        }
        named.push_back(std::move(n));
    }
    const int64_t found = int64_t(named.size());
    auto first_day = [&](size_t k) { return pics[named[k].st.pics.front()].day; };
    auto last_day_of = [&](size_t k) { return pics[named[k].st.pics.back()].day; };
    auto larger = [&](size_t a, size_t b) { return named[a].st.pics.size() > named[b].st.pics.size(); };

    // trips: one stop after the other with no more than kTripGap days between them (home in between ends a trip), each
    // its kTripStops largest stops. First the largest trip of each year gets its largest stop (every year is in the film);
    // then the trips are filled out, those first, then the others by size, while there is room for max_stops.
    std::vector<std::vector<size_t>> trips;
    for (size_t k = 0; k < named.size(); k++) {
        if (trips.empty() || first_day(k) - last_day_of(trips.back().back()) > kTripGap) trips.emplace_back();
        trips.back().push_back(k);
    }
    std::vector<size_t> trip_size(trips.size(), 0);
    for (size_t i = 0; i < trips.size(); i++) {
        std::stable_sort(trips[i].begin(), trips[i].end(), larger);            // largest first
        if (trips[i].size() > kTripStops) trips[i].resize(kTripStops);
        for (size_t k : trips[i]) trip_size[i] += named[k].st.pics.size();
    }
    auto bigger_trip = [&](size_t a, size_t b) { return trip_size[a] > trip_size[b]; };
    std::vector<size_t> best, order;
    {
        std::map<int, size_t> best_of_year;
        for (size_t i = 0; i < trips.size(); i++) {
            const int y = year_of(first_day(trips[i].front()));
            auto it = best_of_year.find(y);
            if (it == best_of_year.end() || trip_size[i] > trip_size[it->second]) best_of_year[y] = i;
        }
        for (auto& [y, i] : best_of_year) best.push_back(i);
        std::stable_sort(best.begin(), best.end(), bigger_trip);
        std::vector<size_t> rest;
        for (size_t i = 0; i < trips.size(); i++) if (!best_of_year.count(year_of(first_day(trips[i].front()))) || best_of_year[year_of(first_day(trips[i].front()))] != i) rest.push_back(i);
        std::stable_sort(rest.begin(), rest.end(), bigger_trip);
        order = best;
        order.insert(order.end(), rest.begin(), rest.end());
    }
    const double span = double(to_day - from_day) / 365.25;      // years
    const int max_stops = o.max_stops > 0 ? o.max_stops : std::clamp(int(std::lround(6 + 2 * span)), 6, 24);
    std::set<size_t> chosen;
    for (size_t i : best) if (int(chosen.size()) < max_stops) chosen.insert(trips[i].front());
    for (size_t i : order)
        for (size_t k : trips[i]) if (int(chosen.size()) < max_stops) chosen.insert(k);
    if (o.all) for (size_t k = 0; k < named.size(); k++) chosen.insert(k);
    const std::vector<size_t> keep(chosen.begin(), chosen.end());      // in time order

    std::vector<Value> out;
    std::set<std::string> cities, countries;
    bool person_check = true;               // the person detector is there (else the faces alone say who is in a photo)
    int chosen_for = 0;
    for (size_t k : keep) {
        if (o.stop && o.stop->load()) break;
        if (o.progress) o.progress(chosen_for++, int(keep.size()));
        const Named& n = named[k];
        const Stop& st = n.st;
        const PlaceSum& pl = places[n.main];
        // the photos shown: landscapes and places only (scene_of(); with_people: people too), the sharpest first, none
        // suggested for deletion if it can be helped; not two taken within a minute of each other. no_people: none with
        // anyone in it (nor any the AI has not looked at). A stop with none left: parts of its other photos, below
        std::vector<size_t> order;
        for (size_t i : st.pics) {
            const Pic& p = pics[i];
            if (p.video || !(p.scenic || (!o.no_people && p.of_people)) || (o.no_people && p.people)) continue;
            order.push_back(i);
        }
        auto score = [&](const Pic& p) {
            double s = p.sharpness * (p.suggest ? 0.05 : 1) * ((p.flags & kBlurry) ? 0.2 : 1);
            if (p.flags & kLandscape) s *= 2.0; else if (p.flags & kPeople) s *= 0.7;
            if (p.flags & (kDocument | kDark | kOverexposed)) s *= 0.2;
            return s;
        };
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return score(pics[a]) > score(pics[b]); });
        // no_people: the faces are not enough (people from behind, far away): the person detector looks at each photo
        // before it is taken (once: what it finds is kept in the catalogue); at most kPeopleLooks photos a stop
        Value picks = Value::array();
        std::vector<int64_t> at;
        int looks = 0;
        for (size_t i : order) {
            if (int(picks.size()) >= o.picks) break;
            bool near = false;
            for (int64_t t : at) if (std::llabs(t - pics[i].taken) < 60) near = true;
            if (near) continue;
            if (o.no_people && person_check) {
                int found = pics[i].persons;
                if (found < 0) {
                    if (looks++ >= kPeopleLooks) break;
                    const Value f = lib.file(pics[i].id);
                    found = shows_people(lib, f["path"].str(), f["ext"].str());
                    if (found == -2) person_check = false;               // no person model: the faces only
                    else if (found >= 0) {
                        std::lock_guard<std::mutex> l(lib.lock());
                        lib.db().prepare("UPDATE files SET persons=? WHERE id=?").bind(1, int64_t(found)).bind(2, pics[i].id).run();
                    }
                }
                if (found == -1 || found > 0) continue;                  // cannot be read, or someone is in it
            }
            picks.push(pics[i].id);
            at.push_back(pics[i].taken);
        }
        // people in every photo there: the parts of them where nobody is, the best few
        if (!picks.size() && o.picks > 0 && o.no_people && person_check) {
            std::vector<size_t> rest;
            for (size_t i : st.pics) if (!pics[i].video && pics[i].safe) rest.push_back(i);
            std::stable_sort(rest.begin(), rest.end(), [&](size_t a, size_t b) { return score(pics[a]) > score(pics[b]); });
            struct Found { PhotoPart part; size_t i; };
            std::vector<Found> found;
            int looked = 0;
            for (size_t i : rest) {
                if (looked++ >= kPartLooks || (o.stop && o.stop->load())) break;
                const Value f = lib.file(pics[i].id);
                PhotoPart part;
                const int got = part_without_people(lib, f["path"].str(), f["ext"].str(), part);
                if (got == -2) break;
                if (got == 1) found.push_back({part, i});
            }
            std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.part.worth > b.part.worth; });
            for (auto& x : found) {
                if (int(picks.size()) >= o.picks) break;
                bool near = false;
                for (int64_t t : at) if (std::llabs(t - pics[x.i].taken) < 60) near = true;
                if (near) continue;
                auto r4 = [](double v) { return std::round(v * 10000) / 10000; };
                Value c = Value::array();
                for (double v : {x.part.x, x.part.y, x.part.w, x.part.h}) c.push(r4(v));
                picks.push(Value::object({{"id", pics[x.i].id}, {"part", c}}));
                at.push_back(pics[x.i].taken);
            }
        }
        auto r3 = [](double v) { return std::round(v * 1000) / 1000; };
        out.push_back(Value::object({{"place", n.name}, {"place_en", n.name_en}, {"country", n.cc}, {"lat", r3(pl.lat)}, {"lon", r3(pl.lon)},
                                     {"start", date_text(pics[st.pics.front()].day)}, {"end", date_text(pics[st.pics.back()].day)},
                                     {"pictures", int64_t(st.pics.size())}, {"picks", picks}}));
        cities.insert(n.name);
        if (!n.cc.empty()) countries.insert(n.cc);
    }    Value list = Value::array();
    for (auto& v : out) list.push(v);
    Value homes = Value::array();
    for (auto& [y, h] : home) homes.push(Value::object({{"year", y}, {"place", places[h].name}, {"place_en", places[h].name_en}}));
    int fy, fm, fd, ty, tm, td;
    civil_from_days(from_day, fy, fm, fd);
    civil_from_days(to_day - 1, ty, tm, td);
    return Value::object({{"from", date_text(from_day)}, {"to", date_text(to_day - 1)},
                          {"years_text", to_day - from_day >= 730 ? std::to_string(fy) + "–" + std::to_string(ty)
                                                                  : month_text(fy, fm) + "–" + month_text(ty, tm)},
                          {"stops", list}, {"homes", homes}, {"home_hidden", o.hide_home}, {"no_people", o.no_people}, {"persons_checked", o.no_people && person_check}, {"found", found},
                          {"pictures", pictures}, {"located", located},
                          {"cities", int64_t(cities.size())}, {"countries", int64_t(countries.size())}});
}

std::string find_kairoframe() {
    std::string p = platform::find_program("kairoframe");
    if (!p.empty()) return p;
#ifdef _WIN32
    if (const char* l = std::getenv("LOCALAPPDATA"); l && *l) p = std::string(l) + "\\KairoFrame\\bin\\kairoframe.exe";
#else
    if (const char* h = std::getenv("HOME"); h && *h) p = std::string(h) + "/.local/share/kairoframe/bin/kairoframe";
#endif
    return !p.empty() && platform::exists(p) ? p : "";
}

namespace {
// the models folder (where places.tsv is): world.json, cities.tsv, music/, sounds/
std::string models_dir(Library& lib) {
    const std::string p = find_places(lib.data());
    return p.empty() ? "" : p.substr(0, p.find_last_of("\\/"));
}
std::vector<std::vector<std::string>> music_rows(Library& lib) {
    std::vector<std::vector<std::string>> rows;
    std::string text, err;
    const std::string dir = models_dir(lib);
    if (dir.empty() || !platform::read_file(dir + platform::native("/music/music.tsv"), text, err)) return rows;
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(p, e - p);
        p = e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> f;
        for (size_t s = 0; s <= line.size(); ) { size_t t = line.find('\t', s); if (t == std::string::npos) t = line.size(); f.push_back(line.substr(s, t - s)); s = t + 1; }
        if (f.size() >= 8) rows.push_back(f);
    }
    return rows;
}
std::string ext_of(const std::string& path) {
    const size_t dot = path.find_last_of('.'), slash = path.find_last_of("\\/");
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
    std::string e = path.substr(dot + 1);
    for (char& c : e) c = char(std::tolower((unsigned char)c));
    return e;
}
bool audio_ext(const std::string& e) { return e == "mp3" || e == "m4a" || e == "aac" || e == "wav" || e == "ogg" || e == "flac" || e == "opus"; }
}  // namespace

Value journey_music(Library& lib) {
    Value list = Value::array();
    for (auto& f : music_rows(lib))
        list.push(Value::object({{"id", f[0]}, {"title", f[2]}, {"title_en", f[3]}, {"mood", f[4]}, {"mood_en", f[5]}, {"author", f[6]}, {"license", f[7]}}));
    return list;
}

std::string journey_music_file(Library& lib, const std::string& id) {
    if (id.empty()) return "";
    for (auto& f : music_rows(lib)) if (f[0] == id) {
        const std::string p = models_dir(lib) + platform::native("/music/") + f[1];
        return platform::exists(p) ? p : "";
    }
    return platform::exists(id) && audio_ext(ext_of(id)) ? id : "";
}

namespace {
std::string replace_all(std::string s, const std::string& from, const std::string& to) {
    for (size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) s.replace(p, from.size(), to);
    return s;
}
bool write_text(const std::string& path, const std::string& text, std::string& error) {
    return platform::write_file_atomic(path, text.data(), text.size(), error);
}
}  // namespace

namespace {
constexpr int kFps = 30;
std::filesystem::path path_of(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }
double on_frame(double t) { return std::round(t * kFps) / kFps; }
double fixed_scale(const JourneyFilm& film, double body, double rest) { return film.seconds > 0 ? std::clamp((film.seconds - rest) / body, 0.5, 2.0) : 1.0; }

// the timing: a title, then for each stop the flight there (longer for a longer way) and a stay; at the end the
// whole route. Scaled to film.seconds when given. Each stop begins on a frame: the film can be cut there.
Value timed(const Value& j, const JourneyFilm& film) {
    const double intro = 1.6, out_fly = 1.8, out_hold = film.ending.empty() ? 3.6 : 7.4;      // time to read the line
    // with photos: the place alone first (0.5 s), the photos coming in one after the other, staying photo_seconds, then
    // going (0.6 s) before the flight (journey.html's timing)
    const double stay = film.photos ? std::clamp(film.photo_seconds, 1.0, 15.0) + 1.1 + 0.18 * 2 : 1.6;
    std::vector<double> fly;
    const auto& stops = j["stops"].items();
    for (size_t i = 0; i < stops.size(); i++) {
        double km = 3000;
        if (i) km = km_between(stops[i - 1]["lat"].num(), stops[i - 1]["lon"].num(), stops[i]["lat"].num(), stops[i]["lon"].num());
        fly.push_back(i == 0 ? 1.7 : std::clamp(0.85 + 0.28 * std::log2(1 + km / 150), 0.9, 2.0));
    }
    double body = 0;
    for (double f : fly) body += f + stay;
    const double scale = fixed_scale(film, body, intro + out_fly + out_hold);      // the stops' times: changed by the ending only when film.seconds is given
    Value data = j, list = Value::array();
    double t = on_frame(intro);
    for (size_t i = 0; i < stops.size(); i++) {
        Value s = stops[i];
        const double a = t + fly[i] * scale, e = on_frame(a + stay * scale);
        s.set("s", t); s.set("a", a); s.set("e", e);
        s.set("photos", Value::array());
        t = e;
        list.push(s);
    }
    data.set("stops", list);
    data.set("lang", film.lang);
    data.set("width", film.width);
    data.set("height", film.height);
    data.set("brand", film.brand);
    data.set("out_fly", t);
    data.set("out_arrive", t + out_fly);
    data.set("duration", on_frame(t + out_fly + out_hold));
    data.set("homes", Value::array());           // where one lives stays out of the film's folder
    data.set("facts", journey_facts(j));
    if (!film.ending.empty()) data.set("ending", Value::object({{"text", film.ending}, {"template", film.ending_template}}));
    if (!film.opening.empty()) data.set("opening", journey_opening(j, film.lang, film.opening, film.opening_own));
    if (!film.closing.empty()) data.set("closing", journey_closing(j, film.lang, film.opening, !film.ending.empty() && film.ending_template == "newyear", film.brand, film.opening_own, film.closing == "own" ? film.closing_own : Value()));
    return data;
}
double opening_of(const Value& data) { return data.has("opening") ? data["opening"]["seconds"].num() : 0; }
double closing_of(const Value& data) { return data.has("closing") ? data["closing"]["seconds"].num() : 0; }
// the sounds of the opening and the closing: {name in models/sounds, when}, in seconds from the whole film's start
std::vector<std::pair<std::string, double>> book_sounds(const Value& data) {
    std::vector<std::pair<std::string, double>> v;
    if (data.has("opening")) {
        const Value o = data["opening"];
        v.push_back({o.has("board") ? "open-twist" : "open-globe", 0});
        const size_t levels = o.has("board") ? o["board"]["levels"].size() : 0;
        if (levels == 2) v.push_back({"flip", 2.86});
        if (levels == 3) { v.push_back({"flip", 2.72}); v.push_back({"flip", 3.16}); }
    }
    if (data.has("closing")) {
        const double at = opening_of(data) + data["duration"].num();
        v.push_back({"close", at});
        if (data["closing"].has("board") || data["closing"].has("year_to")) v.push_back({"flip", at + (data["closing"].has("board") ? 3.14 : 3.0)});
    }
    return v;
}

// the photos of a stop: each one's large picture (made now when it was never opened), copied into the project's assets
Value photos_of(Library& lib, const Value& stop, const Tools& tools, const std::string& assets) {
    const std::string sep = platform::native("/");
    Value files = Value::array();
    for (auto& pick : stop["picks"].items()) {
        const bool part = pick.has("part");                  // a part of the photo: {id, part: [x, y, w, h]}, of the picture as shown
        const Value id = part ? pick["id"] : pick;
        const Value f = lib.file(id.integer());
        if (f.is_null() || f["thumb"].str().empty()) continue;
        const std::string key = f["thumb"].str(), prev = lib.preview_path(key);
        std::string err, bytes;
        if (!platform::exists(prev) && !make_preview(f["path"].str(), f["ext"].str(), f["kind"].str(), prev, tools, err))
            lib.log("journey", f["path"].str(), "the large picture could not be made: " + err);
        if (part) {
            Decoded d;
            const auto& c = pick["part"].items();
            if (c.size() != 4 || !platform::read_file(f["path"].str(), bytes, err) || !decode_small(f["ext"].str(), bytes, 2400, d, err)) { lib.log("journey", f["path"].str(), "a part of it could not be made: " + err); continue; }
            const Image cut = crop(d.img, int(c[0].num() * d.img.w), int(c[1].num() * d.img.h), int(c[2].num() * d.img.w), int(c[3].num() * d.img.h));
            const std::string name = "p" + std::to_string(id.integer()) + "-part.webp";
            if (cut.empty() || !write_text(assets + sep + name, encode_webp(resize_fit(cut, 1200), 90.f), err)) continue;
            files.push("assets/" + name);
            continue;
        }
        const std::string src = platform::exists(prev) ? prev : lib.thumb_path(key);
        const std::string name = "p" + std::to_string(id.integer()) + ".webp";
        if (!platform::read_file(src, bytes, err) || !write_text(assets + sep + name, bytes, err)) {
            lib.log("journey", src, "not copied into the film: " + err);
            continue;
        }
        files.push("assets/" + name);
    }
    return files;
}

bool world_map(Library& lib, std::string& world, std::string& error) {          // beside the table of places
    const std::string dir = models_dir(lib);
    if (!dir.empty() && platform::read_file(dir + platform::native("/world.json"), world, error)) return true;
    error = "the world map (models/world.json) is missing: " + error;
    return false;
}

// the person's own endings, as scripts of the page
std::string own_scripts(Library& lib) {
    std::string s;
    for (auto& e : own_endings(lib)) s += "<script src=\"assets/my-" + e.id + ".js\"></script>\n";
    return s;
}

bool write_page(Library& lib, const std::string& dir, const JourneyFilm& film, const Value& data, double seconds, const std::string& audio, const std::string& world, std::string& error, bool blur = false) {
    const std::string sep = platform::native("/"), assets = dir + sep + "assets";
    char dur[32];
    // whole frames, and a hair more: KairoFrame rounds down, and a part a frame short would put the next ones out of step
    std::snprintf(dur, sizeof dur, "%.5f", (double(std::llround(seconds * kFps)) + 0.02) / kFps);
    std::string html = replace_all(kJourneyHtml, "{{W}}", std::to_string(film.width));
    html = replace_all(html, "{{H}}", std::to_string(film.height));
    html = replace_all(html, "{{D}}", dur);
    html = replace_all(html, "{{LANG}}", html_lang(film.lang));
    html = replace_all(html, "{{FX}}", blur ? " data-kf-fx=\"motion-blur(samples: 6, shutter: 180)\"" : "");
    own_fonts(html, film.lang, models_dir(lib) + sep + "fonts", dir);
    html = replace_all(html, "{{AUDIO}}", audio);
    html = replace_all(html, "{{ENDINGS}}", own_scripts(lib));
    for (auto& e : own_endings(lib)) {
        std::string js;
        if (!platform::read_file(e.file, js, error) || !write_text(assets + sep + "my-" + e.id + ".js", js, error)) return false;
    }
    return write_text(dir + sep + "index.html", html, error) && write_text(assets + sep + "lang.js", lang_js(), error) && write_text(assets + sep + "ending.js", kEndingJs, error) && write_text(assets + sep + "bookends.js", kBookendsJs, error) &&
           write_text(assets + sep + "data.js", "window.KP_JOURNEY = " + data.dump() + ";\n", error) &&
           write_text(assets + sep + "world.js", "window.KP_WORLD = " + world + ";\n", error);
}

std::string sound_file(Library& lib, const std::string& name) {
    const std::string base = models_dir(lib) + platform::native("/sounds/") + name;
    for (const char* e : {".ogg", ".wav", ".mp3"}) if (platform::exists(base + e)) return base + e;
    return "";
}
std::string film_ffmpeg() {                       // KairoFrame's, else ours
    const std::string kf = find_kairoframe();
    std::string ff = kf.substr(0, kf.find_last_of("\\/")) + platform::native("/ffmpeg/ffmpeg");
#ifdef _WIN32
    ff += ".exe";
#endif
    return !kf.empty() && platform::exists(ff) ? ff : find_tools().ffmpeg;
}
}  // namespace

std::string ending_page(Library& lib, const JourneyFilm& film) {
    std::string html = replace_all(kJourneyHtml, "{{W}}", std::to_string(film.width));
    html = replace_all(html, "{{H}}", std::to_string(film.height));
    html = replace_all(html, "{{D}}", "10");
    html = replace_all(html, "{{FX}}", "");
    html = replace_all(html, "{{LANG}}", html_lang(film.lang));
    own_fonts(html, film.lang, models_dir(lib) + platform::native("/fonts"), "");
    html = replace_all(html, "{{ENDINGS}}", own_scripts(lib));
    return replace_all(html, "{{AUDIO}}", "");
}
std::string own_endings_dir(Library& lib) { return lib.data() + platform::native("/journey/endings"); }
std::vector<EndingLook> own_endings(Library& lib) {
    namespace fs = std::filesystem;
    std::vector<EndingLook> v;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(path_of(own_endings_dir(lib)), ec)) {
        const std::u8string n8 = e.path().filename().u8string(), p8 = e.path().u8string();
        const std::string name(n8.begin(), n8.end());
        if (name.size() < 4 || name.size() > 43 || name.compare(name.size() - 3, 3, ".js") != 0) continue;
        EndingLook l{name.substr(0, name.size() - 3), "", "", std::string(p8.begin(), p8.end())};
        if (l.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos) continue;
        bool taken = false;
        for (auto& k : kEndings) taken = taken || k.id == l.id;
        if (taken) continue;
        // its names: "// KairoPhoto ending: dawn | 晨光 | Dawn"
        std::string text, err;
        if (!platform::read_file(l.file, text, err) || text.size() > (1u << 20)) continue;
        std::string first = text.substr(0, std::min<size_t>(text.find('\n'), 300));
        while (!first.empty() && (first.back() == '\r' || first.back() == ' ')) first.pop_back();
        const size_t a = first.find('|'), b = a == std::string::npos ? a : first.find('|', a + 1);
        auto trim = [](std::string s) { while (!s.empty() && s[0] == ' ') s.erase(0, 1); while (!s.empty() && s.back() == ' ') s.pop_back(); return s; };
        if (first.find("KairoPhoto ending:") != std::string::npos && b != std::string::npos) { l.zh = trim(first.substr(a + 1, b - a - 1)); l.en = trim(first.substr(b + 1)); }
        if (l.zh.empty()) l.zh = l.id;
        if (l.en.empty()) l.en = l.id;
        v.push_back(l);
    }
    std::sort(v.begin(), v.end(), [](const EndingLook& a, const EndingLook& b) { return a.id < b.id; });
    return v;
}
bool known_ending(Library& lib, const std::string& id) {
    for (auto& e : kEndings) if (e.id == id) return true;
    for (auto& e : own_endings(lib)) if (e.id == id) return true;
    return false;
}

bool bookend_picture(Library& lib, const Value& j, const JourneyFilm& film, bool closing, double at, const std::string& out, std::string& error) {
    namespace fs = std::filesystem;
    const std::string kf = find_kairoframe(), sep = platform::native("/");
    if (kf.empty()) { error = "KairoFrame is not installed (it draws the picture): https://github.com/aisnote/kairoframe"; return false; }
    Value data = timed(j, film);
    const double long_ = closing ? closing_of(data) : opening_of(data), end = data["duration"].num();
    if (long_ <= 0) { error = closing ? "the film has no closing" : "the film has no opening"; return false; }
    data.set("t0", closing ? end : -long_); data.set("t1", closing ? end + long_ : 0.0);
    std::string world, got, bytes;
    if (!world_map(lib, world, error)) return false;
    const std::string dir = lib.data() + platform::native("/journey/picture-") + platform::random_token(4), png = dir + sep + "picture.png";
    struct Clean { fs::path p; ~Clean() { std::error_code e; fs::remove_all(p, e); } } clean{path_of(dir)};
    if (!platform::make_dirs(dir + sep + "assets") || !write_page(lib, dir, film, data, long_, "", world, error)) { if (error.empty()) error = "cannot make the folder " + dir; return false; }
    char when[32];
    std::snprintf(when, sizeof when, "%.2f", std::clamp(at, 0.0, long_ - 0.04));
    Image img;
    if (!platform::run({kf, "frame", dir, "--at", when, "-o", png, "--json"}, got, 3 * 60 * 1000, error) || !platform::read_file(png, bytes, error) || !decode_png(bytes, img, error)) { error = "the picture could not be drawn: " + error; return false; }
    return write_text(out, encode_jpeg(resize_fit(img, 1280), 90), error);
}

bool ending_picture(Library& lib, const Value& j, const JourneyFilm& film, double at, const std::string& out, std::string& error) {
    namespace fs = std::filesystem;
    const std::string kf = find_kairoframe(), sep = platform::native("/");
    if (kf.empty()) { error = "KairoFrame is not installed (it draws the picture): https://github.com/aisnote/kairoframe"; return false; }
    Value data = timed(j, film);
    const double t0 = data["out_fly"].num(), end = data["duration"].num();
    data.set("t0", t0);
    data.set("preview", true);
    std::string world, got;
    if (!world_map(lib, world, error)) return false;
    const std::string dir = lib.data() + platform::native("/journey/picture-") + platform::random_token(4);
    struct Clean { fs::path p; ~Clean() { std::error_code e; fs::remove_all(p, e); } } clean{path_of(dir)};
    if (!platform::make_dirs(dir + sep + "assets") || !write_page(lib, dir, film, data, end - t0, "", world, error)) { if (error.empty()) error = "cannot make the folder " + dir; return false; }
    char when[32];
    std::snprintf(when, sizeof when, "%.2f", std::clamp(data["out_arrive"].num() - t0 + at, 0.0, end - t0 - 0.1));
    const std::string png = dir + sep + "picture.png";
    std::string bytes;
    Image img;
    if (!platform::run({kf, "frame", dir, "--at", when, "-o", png, "--json"}, got, 3 * 60 * 1000, error) || !platform::read_file(png, bytes, error) || !decode_png(bytes, img, error)) { error = "the picture could not be drawn: " + error; return false; }
    if (!out.empty() && !write_text(out, encode_jpeg(resize_fit(img, 1280), 90), error)) return false;
    if (img.rgb.size() > 2 && img.rgb[0] == 255 && img.rgb[1] == 0 && img.rgb[2] == 255) { error = "the ending template \"" + film.ending_template + "\" does not work" + (out.empty() ? ": see its preview" : ": the picture says why"); return false; }
    return true;
}

std::string ending_data(const Value& j, const JourneyFilm& film) {
    Value data = timed(j, film);
    data.set("preview", true);
    return "window.KP_JOURNEY = " + data.dump() + ";\n";
}
std::string world_js(Library& lib) {
    std::string world, err;
    return world_map(lib, world, err) ? "window.KP_WORLD = " + world + ";\n" : "";
}

double write_journey_project(Library& lib, const Value& j, const JourneyFilm& film, const Tools& tools, const std::string& dir,
                             std::string& error) {
    const std::string sep = platform::native("/");
    const std::string assets = dir + sep + "assets";
    if (!platform::make_dirs(assets)) { error = "cannot make the folder " + assets; return -1; }
    if (!j["stops"].size()) { error = "no stops: no trips with enough pictures in this time"; return -1; }
    std::string world;
    if (!world_map(lib, world, error)) return -1;

    Value data = timed(j, film), list = Value::array();
    for (auto& x : data["stops"].items()) {
        Value s = x;
        if (film.photos) s.set("photos", photos_of(lib, s, tools, assets));
        list.push(s);
    }
    data.set("stops", list);
    // photos of an earlier film in this folder that this one does not show: deleted (a photo taken out stays out)
    {
        std::set<std::string> used;
        for (auto& s : list.items()) for (auto& p : s["photos"].items()) used.insert(p.str().substr(p.str().find('/') + 1));
        std::vector<std::string> stale;
        platform::walk(assets, {}, [&](const platform::DirEntry& e) {
            const std::string name = e.path.substr(e.path.find_last_of("\\/") + 1);
            if (name.size() > 6 && name[0] == 'p' && name.compare(name.size() - 5, 5, ".webp") == 0 && !used.count(name)) stale.push_back(e.path);
        }, [](const std::string&, const std::string&) {});
        for (auto& p : stale) platform::remove_file(p);
    }
    const double opening = opening_of(data), closing = closing_of(data), body = data["duration"].num(), duration = opening + body + closing;
    data.set("t0", -opening); data.set("t1", body + closing);

    // the sound: the music under the whole film (faded in and out), a whoosh for each flight, a pop for each photo
    std::string audio;
    auto num = [](double v) { char b[32]; std::snprintf(b, sizeof b, "%.3f", v); return std::string(b); };
    auto copy_in = [&](const std::string& from, const std::string& name) {
        std::string bytes, err;
        return platform::read_file(from, bytes, err) && write_text(assets + sep + name, bytes, err);
    };
    if (!film.music.empty()) {
        const std::string name = "music." + ext_of(film.music);
        if (!copy_in(film.music, name)) { error = "the music could not be read: " + film.music; return -1; }
        // the opening and the closing have sounds of their own; without them the music goes all the way
        const double m0 = film.sounds ? opening : 0, m1 = film.sounds ? opening + body : duration;
        audio += "<audio src=\"assets/" + name + "\" data-start=\"" + num(m0) + "\" data-duration=\"" + num(m1 - m0) +
                 "\" data-volume=\"0.7\" data-fade-in=\"1\" data-fade-out=\"3\"></audio>\n";
    }
    if (film.sounds) {
        std::string whoosh = sound_file(lib, "whoosh"), pop = sound_file(lib, "pop");
        for (auto* s : {&whoosh, &pop}) {
            if (s->empty()) continue;
            const std::string name = (s == &whoosh ? "whoosh." : "pop.") + ext_of(*s);
            *s = copy_in(*s, name) ? "assets/" + name : "";
        }
        for (auto& s : list.items()) {
            if (!whoosh.empty())
                audio += "<audio src=\"" + whoosh + "\" data-start=\"" + num(opening + s["s"].num()) + "\" data-duration=\"1.5\" data-volume=\"0.35\"></audio>\n";
            if (!pop.empty())
                for (size_t k = 0; k < s["photos"].size(); k++)      // as each card comes in (journey.html: s.a + .5 + .18 k)
                    audio += "<audio src=\"" + pop + "\" data-start=\"" + num(opening + s["a"].num() + 0.55 + 0.18 * double(k)) + "\" data-duration=\"1\" data-volume=\"0.3\"></audio>\n";
        }
        for (auto& [name, when] : book_sounds(data)) {
            const std::string f = sound_file(lib, name);
            if (f.empty() || !copy_in(f, name + "." + ext_of(f))) continue;
            audio += "<audio src=\"assets/" + name + "." + ext_of(f) + "\" data-start=\"" + num(when) + "\" data-duration=\"" + num(name == "flip" ? 0.6 : name == "close" ? closing : opening) + "\" data-volume=\"1\"></audio>\n";
        }
    }
    return write_page(lib, dir, film, data, duration, audio, world, error) ? duration : -1;
}

namespace {
constexpr int kRate = 48000;
using Sound = std::vector<int16_t>;               // stereo
bool decode_sound(const std::string& ff, const std::string& path, double most, const std::atomic<bool>* stop, Sound& s, std::string& error) {
    std::string raw;
    if (!platform::run({ff, "-v", "error", "-i", path, "-vn", "-t", std::to_string(most), "-f", "s16le", "-ac", "2", "-ar", std::to_string(kRate), "-"}, raw, 10 * 60 * 1000, error, stop)) return false;
    s.resize(raw.size() / 4 * 2);
    std::memcpy(s.data(), raw.data(), s.size() * 2);
    if (s.empty()) error = "no sound in " + path;
    return !s.empty();
}

// The film's sound as a WAV file, a second at a time: the music at 0.7, played again from the start (3 s into each other)
// when it is shorter, faded in over 1 s and out over 3 s; a whoosh at each flight, a pop at each photo.
bool mix_sound(Library& lib, const Value& data, const JourneyFilm& film, const std::string& ff, const std::string& path, const std::atomic<bool>* stop, std::string& error) {
    const double opening = opening_of(data), body = data["duration"].num(), seconds = opening + body + closing_of(data);
    const int64_t total = int64_t(seconds * kRate);
    // the opening and the closing have sounds of their own; without them the music goes all the way
    const int64_t m0 = film.sounds ? int64_t(opening * kRate) : 0, m1 = film.sounds ? int64_t((opening + body) * kRate) : total;
    Sound music, whoosh, pop;
    if (!film.music.empty() && !decode_sound(ff, film.music, std::min(seconds + 1, 1800.0), stop, music, error)) { error = "the music could not be read: " + error; return false; }
    std::string none;
    if (film.sounds) {
        if (const std::string f = sound_file(lib, "whoosh"); !f.empty()) decode_sound(ff, f, 1.5, stop, whoosh, none);
        if (const std::string f = sound_file(lib, "pop"); !f.empty()) decode_sound(ff, f, 1, stop, pop, none);
    }
    struct Event { int64_t at; const Sound* s; float gain; };
    std::vector<Event> events;
    std::map<std::string, Sound> own;
    if (film.sounds) for (auto& [name, when] : book_sounds(data)) {
        if (!own.count(name)) if (const std::string f = sound_file(lib, name); !f.empty()) decode_sound(ff, f, 7, stop, own[name], none);
        if (!own[name].empty()) events.push_back({int64_t(when * kRate), &own[name], 1.f});
    }
    for (auto& s : data["stops"].items()) {
        if (!whoosh.empty()) events.push_back({int64_t((opening + s["s"].num()) * kRate), &whoosh, 0.35f});
        if (!pop.empty()) for (size_t k = 0; k < s["photos"].size(); k++) events.push_back({int64_t((opening + s["a"].num() + 0.55 + 0.18 * double(k)) * kRate), &pop, 0.3f});
    }
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.at < b.at; });

    std::ofstream f(path_of(path), std::ios::binary);
    auto u32 = [&](uint32_t v) { const char b[4] = {char(v), char(v >> 8), char(v >> 16), char(v >> 24)}; f.write(b, 4); };
    auto u16 = [&](uint16_t v) { const char b[2] = {char(v), char(v >> 8)}; f.write(b, 2); };
    const uint32_t bytes = uint32_t(total * 4);
    f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8); u32(16); u16(1); u16(2); u32(kRate); u32(kRate * 4); u16(4); u16(16); f.write("data", 4); u32(bytes);

    const int64_t len = int64_t(music.size() / 2), cross = len > 20 * kRate ? 3 * kRate : 0, turn = std::max<int64_t>(1, len - cross);
    size_t first = 0;
    std::vector<float> mix(size_t(kRate) * 2);
    Sound block(mix.size());
    for (int64_t from = 0; from < total; from += kRate) {
        if (stop && stop->load()) { error = "stopped"; return false; }
        const int64_t n = std::min<int64_t>(kRate, total - from);
        std::fill(mix.begin(), mix.end(), 0.f);
        if (len) for (int64_t i = 0; i < n; i++) {
            const int64_t t = from + i - m0, play = t / turn, at = t % turn;
            if (t < 0 || t >= m1 - m0) continue;
            const float in = std::min(1.f, float(t) / kRate), end = std::min(1.f, float(m1 - m0 - t) / (3.f * kRate));
            float l = 0, r = 0;
            auto take = [&](int64_t p, float g) { if (p < len) { l += g * music[size_t(p) * 2]; r += g * music[size_t(p) * 2 + 1]; } };
            const float x = cross && at < cross && play > 0 ? float(at) / float(cross) : 1.f;      // the turn: the one coming in, the one before going out
            take(at, std::sqrt(x));
            if (x < 1) take(turn + at, std::sqrt(1 - x));
            mix[size_t(i) * 2] = l * 0.7f * in * end; mix[size_t(i) * 2 + 1] = r * 0.7f * in * end;
        }
        while (first < events.size() && events[first].at + 8 * kRate < from) first++;
        for (size_t k = first; k < events.size() && events[k].at < from + n; k++) {
            const Event& e = events[k];
            const int64_t el = int64_t(e.s->size() / 2);
            for (int64_t i = std::max<int64_t>(0, e.at - from); i < n && from + i - e.at < el; i++) {
                const size_t p = size_t(from + i - e.at) * 2;
                mix[size_t(i) * 2] += e.gain * (*e.s)[p]; mix[size_t(i) * 2 + 1] += e.gain * (*e.s)[p + 1];
            }
        }
        for (size_t i = 0; i < size_t(n) * 2; i++) block[i] = int16_t(std::clamp(mix[i], -32767.f, 32767.f));
        f.write(reinterpret_cast<const char*>(block.data()), std::streamsize(n * 4));
    }
    f.close();
    if (!f) { error = "cannot write " + path; return false; }
    return true;
}
}  // namespace

bool make_film(Library& lib, const Value& j, const JourneyFilm& film, const Tools& tools, const std::string& work, const std::string& out,
               const std::string& poster, const std::function<void(const FilmProgress&)>& progress, const std::atomic<bool>* stop, double& seconds, std::string& error,
               const FilmBefore* before) {
    namespace fs = std::filesystem;
    const std::string sep = platform::native("/"), kf = find_kairoframe(), ff = film_ffmpeg();
    if (kf.empty()) { error = "KairoFrame is not installed (it renders the film): https://github.com/aisnote/kairoframe"; return false; }
    if (ff.empty()) { error = "ffmpeg is missing (it joins the film's parts)"; return false; }
    if (!j["stops"].size()) { error = "no stops: no trips with enough pictures in this time"; return false; }
    if (!platform::make_dirs(work)) { error = "cannot make the folder " + work; return false; }
    std::string world;
    if (!world_map(lib, world, error)) return false;
    auto stopped = [&] { if (!stop || !stop->load()) return false; error = "stopped"; return true; };
    auto rm = [](const std::string& p) { std::error_code ec; fs::remove_all(path_of(p), ec); };
    auto failed = [&](const std::string& what, const std::string& got) {
        error = what + ": " + error;
        try {
            const Value v = Value::parse(got);
            if (v["error"].has("message")) error += ": " + v["error"]["message"].str() + (v["error"].has("hint") ? " (" + v["error"]["hint"].str() + ")" : "");
        } catch (...) {}
        return false;
    };

    Value data = timed(j, film);
    const size_t n = data["stops"].size(), each = 6;
    const char* crf = data["duration"].num() > 300 ? "25" : "21";        // a long film: smaller, it is to be sent to a phone
    const double opening = opening_of(data), body = data["duration"].num(), closing = closing_of(data);
    const auto from_of = [&](size_t i) { return i == 0 ? 0.0 : i >= n ? body : data["stops"].items()[i]["s"].num(); };
    // the parts: the opening, some stops at a time, the closing. Each begins with a key frame, so that the film can be cut there
    enum Kind { kOpening, kStops, kClosing };
    struct Part { std::string name; double t0, t1; Kind kind; size_t from = 0, to = 0; };
    std::vector<Part> all;
    if (opening > 0) all.push_back({"opening", -opening, 0, kOpening});
    for (size_t from = 0; from < n; from += each) {
        char name[32];
        std::snprintf(name, sizeof name, "part-%03d", int(from / each));
        all.push_back({name, from_of(from), from_of(std::min(n, from + each)), kStops, from, std::min(n, from + each)});
    }
    if (closing > 0) all.push_back({"closing", body, body + closing, kClosing});
    const auto frames = [](double s) { return std::llround(s * kFps); };
    std::string got, parts;
    if (before && !platform::exists(work + sep + "taken.txt")) {
        // what stays as it was: cut out of the film before, by the frames' numbers (times may be off by one)
        const size_t last = (n - 1) / each;
        struct Piece { std::string name; long long frames; };            // frames -1: not known, and not taken
        std::vector<Piece> pieces;
        if (before->opening > 0) pieces.push_back({before->new_opening ? "" : "opening", frames(before->opening)});
        for (auto& x : all) if (x.kind == kStops) pieces.push_back({before->new_ending && x.from / each == last ? "" : x.name, before->new_ending && x.from / each == last ? -1 : frames(x.t1 - x.t0)});
        if (before->closing > 0 && !before->new_ending) pieces.push_back({before->new_closing ? "" : "closing", frames(before->closing)});
        std::string at;
        long long sum = 0;
        for (size_t i = 0; i + 1 < pieces.size(); i++) at += (i ? "," : "") + std::to_string(sum += pieces[i].frames);
        std::string probe = ff, e;
        probe.replace(probe.rfind("ffmpeg"), 6, "ffprobe");
        std::vector<std::string> cmd = {ff, "-hide_banner", "-loglevel", "error", "-y", "-i", before->file, "-map", "0:v", "-c", "copy"};
        if (!at.empty()) for (const std::string& x : {std::string("-f"), std::string("segment"), std::string("-segment_frames"), at, std::string("-reset_timestamps"), std::string("1")}) cmd.push_back(x);
        cmd.push_back(work + sep + (at.empty() ? "cut-0.mp4" : "cut-%d.mp4"));
        bool good = platform::run(cmd, got, 60 * 60 * 1000, e, stop);
        if (stopped()) return false;
        // as long as they must be? If not (another program made the film, or other options), the whole film is made
        for (size_t i = 0; good && i < pieces.size(); i++) {
            const std::string f = work + sep + "cut-" + std::to_string(i) + ".mp4";
            if (pieces[i].frames < 0) continue;
            good = platform::run({probe, "-v", "error", "-select_streams", "v:0", "-count_packets", "-show_entries", "stream=nb_read_packets", "-of", "csv=p=0", f}, got, 10 * 60 * 1000, e, stop) && std::atoll(got.c_str()) == pieces[i].frames;
        }
        if (stopped()) return false;
        for (size_t i = 0; i < pieces.size(); i++) {
            const std::string f = work + sep + "cut-" + std::to_string(i) + ".mp4", to = work + sep + pieces[i].name + ".mp4";
            std::error_code ec;
            if (good && !pieces[i].name.empty() && !platform::exists(to) && std::any_of(all.begin(), all.end(), [&](const Part& x) { return x.name == pieces[i].name; })) fs::rename(path_of(f), path_of(to), ec);
            platform::remove_file(f);
        }
        if (!good) lib.log("journey", before->file, "nothing can be taken from it: the film is made as a whole");
        if (!write_text(work + sep + "taken.txt", good ? "taken" : "nothing", error)) return false;
    }
    FilmProgress p;
    p.parts = int(all.size());
    p.seconds = seconds = opening + body + closing;
    for (auto& x : all) {
        const std::string dir = work + sep + x.name, done = dir + ".mp4", making = dir + ".new.mp4";
        parts += "file '" + x.name + ".mp4'\n";
        if (stopped()) return false;
        if (progress) progress(p);
        if (!platform::exists(done)) {
            rm(dir);
            const std::string assets = dir + sep + "assets";
            if (!platform::make_dirs(assets)) { error = "cannot make the folder " + assets; return false; }
            // the whole route, and the photos of these stops and the one before (still going when this part begins)
            Value part = data, list = Value::array();
            size_t i = 0;
            for (auto& q : data["stops"].items()) {
                Value s = q;
                if (film.photos && x.kind == kStops && i + 1 >= x.from && i < x.to) s.set("photos", photos_of(lib, s, tools, assets));
                list.push(s);
                i++;
            }
            part.set("stops", list);
            part.set("t0", x.t0); part.set("t1", x.t1);
            if (!write_page(lib, dir, film, part, x.t1 - x.t0, "", world, error, x.kind != kStops)) return false;
            if (stopped()) return false;
            error.clear();
            if (!platform::run({kf, "render", dir, "-o", making, "--quality", "standard", "--crf", crf, "--no-skip", "--json"}, got, 60 * 60 * 1000, error, stop) || !platform::exists(making))
                return stopped() ? false : failed("KairoFrame could not render the film", got);
            if (x.kind == kStops && x.to == n && !poster.empty()) {
                char at[32];
                std::snprintf(at, sizeof at, "%.2f", std::max(0.0, x.t1 - x.t0 - 0.5));
                std::string e;
                if (platform::run({kf, "frame", dir, "--at", at, "-o", work + sep + "last.png", "--json"}, got, 5 * 60 * 1000, e, stop)) e.clear();
                else lib.log("journey", work, "the film's picture could not be made: " + e);
            }
            std::error_code ec;
            fs::rename(path_of(making), path_of(done), ec);
            if (ec) { error = "cannot write " + done; return false; }
            rm(dir);
            p.fresh += x.t1 - x.t0;
        }
        p.part++;
        p.made = x.t1 + opening;
        if (progress) progress(p);
    }

    // the sound needs to know how many photos each stop has
    p.sound = true;
    if (progress) progress(p);
    {
        Value list = Value::array();
        for (auto& x : data["stops"].items()) { Value s = x; if (film.photos) s.set("photos", s["picks"]); list.push(s); }
        data.set("stops", list);
    }
    const bool sound = !film.music.empty() || film.sounds;
    const std::string wav = work + sep + "sound.wav", list = work + sep + "parts.txt";
    if (!write_text(list, parts, error)) return false;
    if (sound && !mix_sound(lib, data, film, ff, wav, stop, error)) return false;
    std::vector<std::string> cmd = {ff, "-hide_banner", "-loglevel", "error", "-y", "-f", "concat", "-safe", "0", "-i", list};
    if (sound) for (const char* a : {"-i", wav.c_str(), "-map", "0:v", "-map", "1:a", "-c:a", "aac", "-b:a", "192k"}) cmd.push_back(a);
    for (const char* a : {"-c:v", "copy", "-movflags", "+faststart", out.c_str()}) cmd.push_back(a);
    error.clear();
    if (!platform::run(cmd, got, 60 * 60 * 1000, error, stop)) { error = stopped() ? "stopped" : "the film's parts could not be joined: " + error; platform::remove_file(out); return false; }
    platform::remove_file(wav);
    if (!poster.empty() && platform::exists(work + sep + "last.png")) {
        std::error_code ec;
        fs::copy_file(path_of(work + sep + "last.png"), path_of(poster), fs::copy_options::overwrite_existing, ec);
        // a small JPEG of it beside (the page shows that one, not the 1 MB PNG)
        std::string e;
        platform::run({ff, "-hide_banner", "-loglevel", "error", "-y", "-i", poster, "-vf", "scale=540:-2", "-pix_fmt", "yuvj420p", "-q:v", "4", poster.substr(0, poster.find_last_of('.')) + ".jpg"}, got, 60 * 1000, e);
    }
    return true;
}

}  // namespace kp
