// bookends.cpp — what a journey film's opening and closing say and show (bookends.js draws them): worked out from the stops
// by fixed rules, the same each time. A word is only used when what it says is so.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <vector>
#include "core/journey.hpp"
#include "core/lang.hpp"

namespace kp {
using json::Value;

namespace {
std::vector<std::string> split(const std::string& s, const std::string& by) {
    std::vector<std::string> v;
    size_t a = 0;
    for (size_t b; (b = s.find(by, a)) != std::string::npos; a = b + by.size()) v.push_back(s.substr(a, b - a));
    v.push_back(s.substr(a));
    return v;
}
size_t letters(const std::string& s) { return size_t(std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; })); }
bool ends(const std::string& s, const std::string& e) { return s.size() > e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }

// a province or state as one says it: 四川省 -> 四川, 加利福尼亚州 -> 加州
std::string spoken(std::string zh) {
    static const std::pair<const char*, const char*> known[] = {{"加利福尼亚州", "加州"}, {"得克萨斯州", "德州"}, {"德克萨斯州", "德州"}, {"佛罗里达州", "佛州"}, {"马萨诸塞州", "麻州"}, {"宾夕法尼亚州", "宾州"}};
    for (auto& [a, b] : known) if (zh == a) return b;
    for (const char* e : {"特别行政区", "维吾尔自治区", "壮族自治区", "回族自治区", "自治区", "省", "市"})
        if (ends(zh, e) && letters(zh) - letters(e) >= 2) { zh.resize(zh.size() - std::string(e).size()); break; }
    return zh;
}
std::string with_article(const std::string& en) {
    static const std::pair<const char*, const char*> known[] = {{"United States", "the USA"}, {"United Kingdom", "the UK"}, {"United Arab Emirates", "the UAE"}, {"Netherlands", "the Netherlands"}, {"Philippines", "the Philippines"},
                                                                {"Maldives", "the Maldives"}, {"Bahamas", "the Bahamas"}, {"Dominican Republic", "the Dominican Republic"}, {"Czech Republic", "the Czech Republic"}};
    for (auto& [a, b] : known) if (en == a) return b;
    return en;
}

// what all the stops have in common: the country, the province or state ("" when they differ)
struct Common { std::string country, region; };
Common common(const Value& j, const std::string& lang) {
    std::string cz, ce, rz, re;
    bool country = true, region = true, first = true;
    for (auto& s : j["stops"].items()) {
        const auto z = split(s["place"].str(), " · "), e = split(s["place_en"].str(), ", ");
        const std::string z1 = z.back(), e1 = e.back(), z2 = z.size() == 3 ? z[1] : "", e2 = e.size() == 3 ? e[1] : "";
        if (first) { cz = z1; ce = e1; rz = z2; re = e2; first = false; }
        else { country = country && (ce.empty() ? z1 == cz : e1 == ce); region = region && (re.empty() ? z2 == rz : e2 == re); }
    }
    Common c;
    if (first || !country || (cz.empty() && ce.empty())) return c;
    const std::string sep = lang == "en" ? ", " : " · ";
    c.country = lang == "en" ? with_article(ce) : split(place_text(lang, cz, ce), sep).back();
    if (!region || (rz.empty() && re.empty()) || rz == cz || re == ce) return c;
    c.region = lang == "en" ? re : split(place_text(lang, spoken(rz) + " · " + cz, re.empty() ? "" : re + ", " + ce), sep).front();
    if (c.region == c.country) c.region.clear();
    return c;
}
// short enough for the board
bool fits(const std::string& s) { return !s.empty() && letters(s) <= (s.size() == letters(s) ? 24u : 12u); }

std::string grouped(int64_t n) { std::string s = std::to_string(n); for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ","); return s; }
int64_t about(double km) { const double r = km >= 10000 ? 1000 : km >= 1000 ? 100 : 10; return int64_t(std::llround(km / r) * r); }
void put(std::string& s, const std::string& what, const std::string& by) { for (size_t p = 0; (p = s.find(what, p)) != std::string::npos; p += by.size()) s.replace(p, what.size(), by); }

// months between the first and the last day asked for
int span_months(const Value& j) {
    int y0 = 0, m0 = 1, y1 = 0, m1 = 1;
    std::sscanf(j["from"].str().c_str(), "%d-%d", &y0, &m0); std::sscanf(j["to"].str().c_str(), "%d-%d", &y1, &m1);
    return (y1 - y0) * 12 + m1 - m0;
}
double middle_lon(const Value& j) {
    double lo = 0, hi = 0, at = 0;
    bool first = true;
    for (auto& s : j["stops"].items()) {
        double x = s["lon"].num();
        if (first) { lo = hi = at = x; first = false; continue; }
        while (x - at > 180) x -= 360;
        while (at - x > 180) x += 360;
        at = x; lo = std::min(lo, x); hi = std::max(hi, x);
    }
    return (lo + hi) / 2;
}

// places one dreams of: those the globe shows on its way round, none in the country of the film
struct City { const char *zh, *tw, *ja, *en; double lat, lon; const char* country; };
constexpr City kCities[] = {
    {"巴黎", "巴黎", "パリ", "Paris", 48.86, 2.35, "FR"}, {"开罗", "開羅", "カイロ", "Cairo", 30.04, 31.24, "EG"}, {"新加坡", "新加坡", "シンガポール", "Singapore", 1.35, 103.82, "SG"}, {"东京", "東京", "東京", "Tokyo", 35.69, 139.69, "JP"},
    {"悉尼", "雪梨", "シドニー", "Sydney", -33.87, 151.21, "AU"}, {"纽约", "紐約", "ニューヨーク", "New York", 40.71, -74.01, "US"}, {"里约", "里約", "リオ", "Rio", -22.91, -43.17, "BR"}, {"雷克雅未克", "雷克雅維克", "レイキャビク", "Reykjavik", 64.15, -21.94, "IS"},
    {"伊斯坦布尔", "伊斯坦堡", "イスタンブール", "Istanbul", 41.01, 28.98, "TR"}, {"开普敦", "開普敦", "ケープタウン", "Cape Town", -33.92, 18.42, "ZA"}, {"孟买", "孟買", "ムンバイ", "Mumbai", 19.08, 72.88, "IN"}, {"伦敦", "倫敦", "ロンドン", "London", 51.51, -0.13, "GB"}, {"墨西哥城", "墨西哥城", "メキシコシティ", "Mexico City", 19.43, -99.13, "MX"}};
Value dream(const Value& j, const std::string& lang) {
    const double mid = middle_lon(j);
    const std::string home = j["stops"].size() ? j["stops"].items()[0]["country"].str() : "";
    std::vector<std::pair<double, const City*>> v;
    for (auto& c : kCities) {
        const double a = std::fmod(c.lon - mid + 720, 360);              // how far round it is, eastwards
        if (v.size() == 5 || home == c.country || a < 104 || a > 318) continue;
        if (std::any_of(v.begin(), v.end(), [&](auto& x) { return std::fabs(x.first - a) < 11; })) continue;
        v.push_back({a, &c});
    }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first < b.first; });
    Value out = Value::array();
    for (auto& [a, c] : v) out.push(Value::object({{"name", lang == "en" ? c->en : lang == "ja" ? c->ja : lang == "tw" ? c->tw : c->zh}, {"lat", c->lat}, {"lon", c->lon}}));
    return out;
}
Value board(const std::string& lang, std::vector<std::string> levels) {
    Value l = Value::array();
    for (auto& x : levels) l.push(x);
    return Value::object({{"before", say(lang, "环游", "Around", "")}, {"after", lang == "ja" ? "一周" : ""}, {"levels", l}});
}
std::string the_world(const std::string& lang) { return say(lang, "世界", "the world", "世界"); }
}  // namespace

bool journey_loops(const Value& j) {
    const auto& s = j["stops"].items();
    if (s.size() < 4) return false;
    const double km = journey_facts(j)["km"].num(), r = std::numbers::pi / 180, la1 = s.front()["lat"].num() * r, la2 = s.back()["lat"].num() * r, dl = (s.back()["lon"].num() - s.front()["lon"].num()) * r;
    const double gap = 6371 * std::acos(std::clamp(std::sin(la1) * std::sin(la2) + std::cos(la1) * std::cos(la2) * std::cos(dl), -1.0, 1.0));
    return km >= 200 && gap <= 0.06 * km && gap <= 400;
}

std::vector<std::string> journey_openings(const Value& j, const std::string& lang) {
    std::vector<std::string> v = {"globe"};
    if (j["stops"].size() >= 2 && fits(common(j, lang).country) && dream(j, lang).size() >= 2) v.push_back("twist");
    return v;
}

namespace {
std::string word(const Value& v, const char* what, size_t most, bool needed) {
    const std::string s = v.str();
    if (s.empty() && needed) throw std::runtime_error(std::string(what) + " is missing");
    // a Latin letter takes about half the room of a Chinese character
    const double room = double(letters(s)) * (s.size() < letters(s) * 3 / 2 ? 0.5 : 1);
    if (room > double(most)) throw std::runtime_error(std::string(what) + " is too long: at most " + std::to_string(most) + " Chinese or Japanese characters, or " + std::to_string(most * 2) + " letters");
    for (char c : s) if (static_cast<unsigned char>(c) < 32) throw std::runtime_error(std::string(what) + ": one line only");
    return s;
}
}  // namespace

Value own_bookend(const Value& own, bool closing) {
    if (own.is_null()) return Value();
    Value o = Value::object();
    if (own.has("tag")) o.set("tag", word(own["tag"], "tag", 10, false));
    if (own.has("board")) {
        const Value b = own["board"];
        const auto& l = b["levels"].items();
        if (l.size() < 2 || l.size() > (closing ? 2u : 3u)) throw std::runtime_error(closing ? "board.levels: two, what it says and what it turns to" : "board.levels: two or three, what it says and what it turns to");
        Value levels = Value::array();
        for (auto& x : l) levels.push(word(x, "board.levels", 10, true));
        Value c = Value::object({{"before", word(b["before"], "board.before", 4, false)}, {"after", word(b["after"], "board.after", 4, false)}, {"levels", levels}});
        if (closing) c.set("gold", "all");
        o.set("board", c);
    }
    if (closing) {
        if (own.has("line")) {
            const std::string s = word(own["line"], "line", 34, true);
            if (std::count(s.begin(), s.end(), '[') != std::count(s.begin(), s.end(), ']') || std::count(s.begin(), s.end(), '[') > 1) throw std::runtime_error("line: one [word] in brackets at most, the one it turns on");
            o.set("line", s);
        }
    } else {
        if (own.has("big")) o.set("big", word(own["big"], "big", 14, true));
        if (own.has("cities")) {
            Value list = Value::array();
            for (auto& c : own["cities"].items()) {
                const double la = c["lat"].num(999), lo = c["lon"].num(999);
                if (std::fabs(la) > 75 || std::fabs(lo) > 180) throw std::runtime_error("cities: each {name, lat (-75 to 75), lon (-180 to 180)}");
                list.push(Value::object({{"name", word(c["name"], "cities: a name", 8, true)}, {"lat", la}, {"lon", lo}}));
            }
            if (list.size() < 2 || list.size() > 5) throw std::runtime_error("cities: two to five");
            o.set("cities", list);
        }
    }
    return o;
}

Value journey_opening(const Value& j, const std::string& lang, const std::string& style, const Value& own) {
    const Value f = journey_facts(j);
    const auto can = journey_openings(j, lang);
    const bool twist = style == "twist" && std::find(can.begin(), can.end(), "twist") != can.end();
    const int64_t stops = f["stops"].integer(), cities = f["cities"].integer(), countries = f["countries"].integer(), years = f["years"].integer(), km = about(f["km"].num());
    const int months = span_months(j);
    const bool a_year = years == 0 && months >= 10 && months <= 13;
    Value o = Value::object({{"style", twist ? "twist" : "globe"}, {"seconds", kOpeningSeconds}, {"year", f["years_text"]},
                             {"tag", a_year ? say(lang, "年度旅行报告", "TRAVEL REPORT", "旅の年間レポート") : say(lang, "旅行报告", "TRAVEL REPORT", "旅のレポート")}});
    std::string big;
    if (twist) {
        const Common c = common(j, lang);
        std::vector<std::string> levels = {the_world(lang), c.country};
        if (fits(c.region)) levels.push_back(c.region);
        o.set("board", board(lang, levels));
        o.set("cities", dream(j, lang));
        if (journey_loops(j) && km < 8000) big = say(lang, "就绕了这么一小圈", "Just one little loop", "ぐるっと、小さく一周");
        else { big = say(lang, "每一站，都在{R}", "Every stop was in {R}", "どこも、{R}の中"); put(big, "{R}", levels.back()); }
    } else {
        Value s = Value::array();
        auto add = [&](int64_t n, const std::string& label) { s.push(Value::object({{"n", n}, {"label", label}})); };
        if (stops > 1 && countries > 1) add(countries, say(lang, "国家", "countries", "か国"));
        if (stops > 1 && cities > 0) add(cities, cities == 1 && lang == "en" ? "city" : say(lang, "城市", "cities", "都市"));
        if (countries <= 1 && stops > cities) add(stops, say(lang, "站", "stops", "か所"));
        if (km >= 100) add(km, say(lang, "公里", "km", "km"));
        o.set("stats", s);
        big = a_year ? say(lang, "这一年，我去了这些地方", "Where the year took me", "この一年で、訪れた場所")
            : years > 0 && months > 13 ? say(lang, "这些年，我去了这些地方", "Where the years took me", "この数年で、訪れた場所") : say(lang, "这一程，我去了这些地方", "Where the road took me", "今回、訪れた場所");
    }
    if (stops == 1) {                                                    // one place: its name says it
        big = split(place_text(lang, f["first"]["place"].str(), f["first"]["place_en"].str()), lang == "en" ? ", " : " · ").front();
        if (a_year) { const std::string name = big; big = say(lang, "这一年，在{P}", "The year, in {P}", "この一年は、{P}"); put(big, "{P}", name); }
    }
    o.set("big", big);
    std::string small = stops == 1 ? "" : say(lang, "{S} 站", "{S} stops", "{S}か所");
    if (km >= 100) small += say(lang, " · 约 {K} 公里", " · about {K} km", " · 約{K}km");
    put(small, "{S}", std::to_string(stops)); put(small, "{K}", grouped(km));
    o.set("small", small);
    if (style == "own" && !own.is_null()) {
        o.set("style", "own");
        for (const char* k : {"tag", "big"}) if (own.has(k)) o.set(k, own[k]);
        if (own.has("board")) {
            o.set("board", own["board"]);
            o.set("stats", Value::array());
            o.set("cities", own.has("cities") ? own["cities"] : dream(j, lang));
        }
    }
    return o;
}

Value journey_closing(const Value& j, const std::string& lang, const std::string& opening, bool new_year, bool brand, const Value& opening_own, const Value& own) {
    const Value f = journey_facts(j);
    const bool loop = journey_loops(j);
    const int months = span_months(j);
    const bool a_year = f["years"].integer() == 0 && months >= 10 && months <= 13;
    const double km = f["km"].num();
    const int64_t ny = f["new_year"].integer();
    Value o = Value::object({{"style", "globe"}, {"seconds", kClosingSeconds}, {"loop", loop}, {"brand", brand ? say(lang, "用 KairoPhoto 制作", "Made with KairoPhoto", "KairoPhoto で作成") : ""}});
    if (new_year) { o.set("year", std::to_string(ny - 1)); o.set("year_to", std::to_string(ny)); }
    else o.set("year", f["years_text"]);
    const Value open = journey_opening(j, lang, opening, opening_own);
    if (opening == "own" && open.has("board")) {                         // one's own: back from the last of its words to the first
        const Value w = open["board"];
        const auto& l = w["levels"].items();
        Value levels = Value::array();
        levels.push(l.back()); levels.push(l.front());
        o.set("board", Value::object({{"before", w["before"]}, {"after", w["after"]}, {"levels", levels}, {"gold", "all"}}));
        o.set("tag", new_year ? say(lang, "新年计划", "NEW YEAR, NEW PLAN", "新年の計画") : say(lang, "下一个计划", "THE NEXT PLAN", "次の計画"));
    } else if (opening == "twist" && open.has("board")) {                // the board of the opening dreams again
        Value b = board(lang, {open["board"]["levels"].items().back().str(), the_world(lang)});
        b.set("gold", "all");
        o.set("board", b);
        o.set("tag", new_year ? say(lang, "新年计划", "NEW YEAR, NEW PLAN", "新年の計画") : say(lang, "下一个计划", "THE NEXT PLAN", "次の計画"));
    } else o.set("tag", new_year ? say(lang, "新的一年", "A NEW YEAR", "新しい年") : say(lang, "走过的路", "THE WAY SO FAR", "歩いてきた道"));
    std::string line;                                                    // [..]: the word it turns on
    if (loop && a_year) line = km < 5000 ? say(lang, "走得不远，却把这一年，走成了[圆]。", "Not so far, and yet the year came [full circle].", "遠くはないけれど、この一年は、ひとつの[円]になった。")
                                         : say(lang, "走了很远，又把这一年，走成了[圆]。", "A long way, and the year came [full circle].", "遠くまで行って、この一年は、ひとつの[円]になった。");
    else if (loop) line = say(lang, "走了一大圈，终点，就在起点旁边。这就是[圆]。", "All that way, to end beside the start: [full circle].", "ぐるりと巡って、終わりは始まりのすぐそば。これが、[円]。");
    else if (new_year) line = say(lang, "这个圆，还差一段，留给[新的一年]。", "The circle still has a gap. It is for [the new year].", "この円には、まだ続きがある。それは[新しい年]に。");
    else line = say(lang, "这个圆，还差一段，留给[下一次出发]。", "The circle still has a gap. It is for [the next journey].", "この円には、まだ続きがある。それは[次の旅]に。");
    o.set("line", line);
    if (!own.is_null()) for (const char* k : {"tag", "board", "line"}) if (own.has(k)) o.set(k, own[k]);
    return o;
}

}  // namespace kp
