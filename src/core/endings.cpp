// endings.cpp — the line that ends a journey film (journey.hpp): what the way adds up to, and a line that says it. The
// lines are written for KairoPhoto, in each language its own (Japanese: lines_ja.cpp; Traditional Chinese: from these). A
// line is only used when what it speaks of is there: {years} from 2 on, {cities} from 3, {countries} from 2, {km} from 1000...
#include <algorithm>
#include <cmath>
#include <ctime>
#include <map>
#include <numbers>
#include <set>
#include "core/journey.hpp"
#include "core/lang.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;

namespace {
// kind: what makes the line fit (see strength()); style: poetic, plain, playful, family, newyear
const std::vector<EndingLine>& chinese() {
    static const std::vector<EndingLine> v = {
        {"laps", "poetic", "走过的路连起来，够绕地球{laps}圈，而每一圈，都记得回来。"},
        {"laps", "poetic", "世界说自己很大，我们就慢慢走，走出了地球{laps}圈的长度。"},
        {"far", "poetic", "约{km}公里，把远方走成了熟悉的名字。"},
        {"far", "poetic", "走了约{km}公里才明白，风景不在路的尽头，在路上。"},
        {"often", "poetic", "去过{cities}座城，却总在{top}，多停一会儿。"},
        {"often", "poetic", "{top}去了{times}次，每一次，都像第一次。"},
        {"halves", "poetic", "从赤道的这一边，走到那一边，星星换了一片，好奇心还是同一颗。"},
        {"wide", "poetic", "最北到{north}，最南到{south}，中间装着晴天，也装着雨天。"},
        {"countries", "poetic", "{countries}个国家的黄昏，都被同一双眼睛，轻轻收下。"},
        {"years", "poetic", "{years}年，{cities}座城，原来时间，也可以用脚步来量。"},
        {"years", "poetic", "日历翻过了{years}年，走过的路，还在地图上亮着。"},
        {"way", "poetic", "从{first}出发，走到{last}，故事还没有写完。"},
        {"way", "poetic", "{first}是开头，{last}是逗号，不是句号。"},
        {"any", "poetic", "走过的路都会发光，尤其是，回头看的时候。"},
        {"any", "poetic", "地图上的线很细，牵着的日子很长。"},
        {"any", "poetic", "远方一个个变成回忆，回忆又一次次，喊我们出发。"},
        {"years", "plain", "{years}年，约{km}公里。下一站见。"},
        {"countries", "plain", "{cities}座城，{countries}个国家，都好好走过了。"},
        {"way", "plain", "从{first}，到{last}。"},
        {"any", "plain", "路还长，慢慢走。"},
        {"any", "plain", "去过，看过，记得。"},
        {"far", "playful", "约{km}公里，鞋子表示，它尽力了。"},
        {"often", "playful", "{top}去了{times}次，再去，就该办会员了。"},
        {"years", "playful", "{cities}座城已打卡，行李箱申请休假。"},
        {"any", "playful", "地球很大，还好，我们有假期。"},
        {"any", "playful", "充电宝和好奇心，都还剩一格，够再走一程。"},
        {"way", "newyear", "从{first}，到{last}，旧年走到这里，新年从这里出发。"},
        {"countries", "newyear", "{cities}座城的风，都吹进了，新的一年。"},
        {"far", "newyear", "把约{km}公里折成一封信，寄给{year}。"},
        {"any", "newyear", "去年的路还亮着，新年的第一步，已经在路上。"},
        {"any", "newyear", "愿{year}的地图上，还有许多，没去过的地方。"},
        {"years", "family", "{years}年里去过的地方，都想和你们，再去一次。"},
        {"countries", "family", "{cities}座城看下来，最好的风景，一直走在我身边。"},
        {"any", "family", "这些路，因为有你们，才叫旅行。"},
        {"any", "family", "谢谢你，陪我把地图，走成了回忆。"},
        {"any", "family", "以后翻开这张地图，每一个亮点，都是我们。"},
    };
    return v;
}
const std::vector<EndingLine>& english() {
    static const std::vector<EndingLine> v = {
        {"laps", "poetic", "Lay these roads end to end, and they circle the earth {laps}. Every time, they came home."},
        {"far", "poetic", "About {km} km, until far away became a list of familiar names."},
        {"far", "poetic", "It took about {km} km to learn that the view was never at the end of the road, but along it."},
        {"often", "poetic", "{cities} cities, and still we always stayed a little longer in {top}."},
        {"often", "poetic", "{times} times to {top}, and every time was the first."},
        {"halves", "poetic", "We crossed the equator and the stars changed, but the wonder was the same."},
        {"wide", "poetic", "North to {north}, south to {south}, and all our weather in between."},
        {"countries", "poetic", "Dusk in {countries} countries, gathered by the same pair of eyes."},
        {"years", "poetic", "{years} years, {cities} cities: it turns out time can be measured in footsteps."},
        {"years", "poetic", "The calendar turned for {years} years; the roads are still lit on the map."},
        {"way", "poetic", "From {first} to {last}, and the story is not finished."},
        {"way", "poetic", "{first} was the opening line. {last} is a comma, not a full stop."},
        {"any", "poetic", "Every road glows a little, most of all when you look back."},
        {"any", "poetic", "The lines on the map are thin; the days they hold are long."},
        {"any", "poetic", "One by one, faraway places became memories, and the memories keep calling us out again."},
        {"years", "plain", "{years} years. About {km} km. See you at the next stop."},
        {"countries", "plain", "{cities} cities, {countries} countries, well walked."},
        {"way", "plain", "From {first} to {last}."},
        {"any", "plain", "A long road yet. No hurry."},
        {"any", "plain", "Went. Saw. Remember."},
        {"far", "playful", "About {km} km. The shoes did their best."},
        {"often", "playful", "{top}, {times} times. They should give us a loyalty card."},
        {"years", "playful", "{cities} cities later, the suitcase has asked for a holiday."},
        {"any", "playful", "It is a big planet. Luckily, there are weekends."},
        {"way", "newyear", "From {first} to {last}: the old year ends here, and the new one sets out."},
        {"countries", "newyear", "The wind of {cities} cities, blowing into the new year."},
        {"far", "newyear", "About {km} km, folded into a letter and sent to {year}."},
        {"any", "newyear", "Last year's roads are still lit; the first step of the new one is on its way."},
        {"any", "newyear", "May the map of {year} still have many places we have not been."},
        {"years", "family", "{years} years of places, and I would go to every one again with you."},
        {"countries", "family", "{cities} cities, and the best view was always the one beside me."},
        {"any", "family", "They were only roads. You made them journeys."},
        {"any", "family", "Thank you for walking this map into memories with me."},
    };
    return v;
}

std::string number(const std::string& lang, int64_t n) {
    if (lang == "zh" || lang == "tw") {
        static const char* d[] = {"零", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
        if (n <= 0 || n > 99) return std::to_string(n);
        if (n == 2) return lang == "tw" ? "兩" : "两";
        if (n < 10) return d[n];
        return std::string(n < 20 ? "" : d[n / 10]) + "十" + (n % 10 ? d[n % 10] : "");
    }
    if (lang == "en") {
        static const char* w[] = {"", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve"};
        if (n >= 1 && n <= 12) return w[n];
    }
    return std::to_string(n);
}
std::string distance(const std::string& lang, double km) {       // rounded: it is "about"
    const int64_t n = km >= 10000 ? int64_t(std::llround(km / 10000)) * 10000 : int64_t(std::llround(km / 1000)) * 1000;
    if (lang == "en") return n >= 1000 ? std::to_string(n / 1000) + ",000" : std::to_string(n);
    if (lang == "ja") return n >= 10000 ? std::to_string(n / 10000) + "万" : std::to_string(n);
    if (n >= 10000) return number(lang, n / 10000) + (lang == "tw" ? "萬" : "万");
    return number(lang, n / 1000) + "千";
}
double km_of(double la1, double lo1, double la2, double lo2) {
    const double r = std::numbers::pi / 180, a = std::sin((la2 - la1) * r / 2), b = std::sin((lo2 - lo1) * r / 2);
    return 12742 * std::asin(std::min(1.0, std::sqrt(a * a + std::cos(la1 * r) * std::cos(la2 * r) * b * b)));
}
}  // namespace

Value journey_facts(const Value& j) {
    const auto& s = j["stops"].items();
    Value f = Value::object({{"stops", int64_t(s.size())}, {"cities", j["cities"]}, {"countries", j["countries"]}, {"years_text", j["years_text"]}});
    if (s.empty()) return f;
    double km = 0;
    size_t north = 0, south = 0, top = 0;
    std::map<std::string, int> times;
    for (size_t i = 0; i < s.size(); i++) {
        if (i) km += km_of(s[i - 1]["lat"].num(), s[i - 1]["lon"].num(), s[i]["lat"].num(), s[i]["lon"].num());
        if (s[i]["lat"].num() > s[north]["lat"].num()) north = i;
        if (s[i]["lat"].num() < s[south]["lat"].num()) south = i;
        if (++times[s[i]["place"].str()] > times[s[top]["place"].str()]) top = i;
    }
    auto place = [&](size_t i) { return Value::object({{"place", s[i]["place"]}, {"place_en", s[i]["place_en"]}, {"lat", s[i]["lat"]}}); };
    const std::string y0 = s.front()["start"].str().substr(0, 4), y1 = s.back()["end"].str().substr(0, 4);
    f.set("years", std::atoll(y1.c_str()) - std::atoll(y0.c_str()));
    f.set("years_text", y0 == y1 ? y0 : y0 + "–" + y1);           // of the stops: the span asked for may begin before and end after
    f.set("km", int64_t(std::llround(km)));                       // from stop to stop in a straight line: less than was travelled
    f.set("first", place(0)); f.set("last", place(s.size() - 1));
    f.set("north", place(north)); f.set("south", place(south));
    std::tm now{};
    platform::local_tm(platform::now_ms() / 1000, now);
    f.set("new_year", now.tm_year + 1900 + (now.tm_mon >= 6 ? 1 : 0));
    f.set("top", place(top)); f.set("top_times", int64_t(times[s[top]["place"].str()]));
    return f;
}

std::vector<std::string> journey_endings(const Value& f, const std::string& lang, const std::string& style) {
    const int64_t years = f["years"].integer(), cities = f["cities"].integer(), countries = f["countries"].integer(), times = f["top_times"].integer();
    const double km = f["km"].num(), north = f["north"]["lat"].num(), south = f["south"]["lat"].num();
    const int64_t laps = int64_t(km / 40075);
    auto name = [&](const char* k) {
        const std::string p = place_text(lang, f[k]["place"].str(), f[k]["place_en"].str());
        return p.substr(0, p.find(lang == "en" ? ", " : " · "));
    };
    const std::string first = name("first"), last = name("last"), up = name("north"), down = name("south"), top = name("top");
    // how much each kind says about this way: 0 not at all
    std::map<std::string, double> weight = {{"any", 0.1},
        {"laps", laps >= 1 ? 3 + 0.2 * double(std::min<int64_t>(laps, 5)) : 0}, {"far", km >= 3000 ? 1 + std::min(km, 40000.0) / 40000 : 0},
        {"often", times >= 3 ? 2 + 0.25 * double(std::min<int64_t>(times, 8)) : 0}, {"halves", north > 1 && south < -1 ? 3.1 : 0},
        {"wide", north - south >= 30 && up != down ? 1.6 + (north - south) / 90 : 0}, {"countries", countries >= 2 ? 0.8 + 0.18 * double(std::min<int64_t>(countries, 12)) : 0},
        {"years", years >= 2 ? 1 + 0.15 * double(std::min<int64_t>(years, 12)) : 0}, {"way", first != last ? 0.9 : 0}};
    const std::map<std::string, std::pair<bool, std::string>> fill = {
        {"{years}", {years >= 2, number(lang, years)}}, {"{cities}", {cities >= 3, number(lang, cities) + (lang == "ja" && cities < 10 ? "つ" : "")}}, {"{countries}", {countries >= 2, number(lang, countries) + (lang == "ja" && countries < 10 ? "つ" : "")}},
        {"{km}", {km >= 1000, distance(lang, km)}}, {"{year}", {f["new_year"].integer() > 0, std::to_string(f["new_year"].integer())}}, {"{times}", {times >= 3, number(lang, times)}}, {"{top}", {!top.empty(), top}},
        {"{laps}", {laps >= 1, lang != "en" ? number(lang, laps) : laps == 1 ? "once" : laps == 2 ? "twice" : number(lang, laps) + " times"}},
        {"{first}", {!first.empty(), first}}, {"{last}", {!last.empty(), last}}, {"{north}", {!up.empty(), up}}, {"{south}", {!down.empty(), down}}};
    struct Found { double w; std::string text; };
    std::vector<Found> found;
    std::map<std::string, int> of_kind;
    for (const EndingLine& l : lang == "ja" ? japanese_endings() : lang == "en" ? english() : chinese()) {
        double w = weight[l.kind];
        if (w <= 0 || l.style != (style.empty() ? "poetic" : style)) continue;
        std::string t = lang == "tw" ? trad(l.text) : l.text;
        bool ok = true;
        for (auto& [k, v] : fill)
            for (size_t p = 0; (p = t.find(k, p)) != std::string::npos; p += v.second.size()) { ok = ok && v.first; t.replace(p, k.size(), v.second); }
        if (!ok) continue;
        if (lang == "en" && !t.empty()) t[0] = char(std::toupper(static_cast<unsigned char>(t[0])));
        found.push_back({w - 1.2 * of_kind[l.kind]++, t});         // one of each kind before the second of any
    }
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.w > b.w; });
    std::vector<std::string> out;
    for (auto& x : found) out.push_back(x.text);
    return out;
}

}  // namespace kp
