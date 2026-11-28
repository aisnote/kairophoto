// places.cpp — reverse geocoding from a table of towns.
#include "core/places.hpp"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include "ai/vision.hpp"
#include "platform/platform.hpp"

namespace kp {

// The states of the United States in Chinese (the table of places has their English names only): a US place is named
// with its state, "皮斯摩海滩 · 加利福尼亚州 · 美国", as a town's name alone often says little there.
static const char* us_state_zh(const std::string& s) {
    static const std::unordered_map<std::string, const char*> m = {
        {"Alabama", "阿拉巴马州"}, {"Alaska", "阿拉斯加州"}, {"Arizona", "亚利桑那州"}, {"Arkansas", "阿肯色州"},
        {"California", "加利福尼亚州"}, {"Colorado", "科罗拉多州"}, {"Connecticut", "康涅狄格州"}, {"Delaware", "特拉华州"},
        {"District of Columbia", "华盛顿特区"}, {"Florida", "佛罗里达州"}, {"Georgia", "佐治亚州"}, {"Hawaii", "夏威夷州"},
        {"Idaho", "爱达荷州"}, {"Illinois", "伊利诺伊州"}, {"Indiana", "印第安纳州"}, {"Iowa", "艾奥瓦州"},
        {"Kansas", "堪萨斯州"}, {"Kentucky", "肯塔基州"}, {"Louisiana", "路易斯安那州"}, {"Maine", "缅因州"},
        {"Maryland", "马里兰州"}, {"Massachusetts", "马萨诸塞州"}, {"Michigan", "密歇根州"}, {"Minnesota", "明尼苏达州"},
        {"Mississippi", "密西西比州"}, {"Missouri", "密苏里州"}, {"Montana", "蒙大拿州"}, {"Nebraska", "内布拉斯加州"},
        {"Nevada", "内华达州"}, {"New Hampshire", "新罕布什尔州"}, {"New Jersey", "新泽西州"}, {"New Mexico", "新墨西哥州"},
        {"New York", "纽约州"}, {"North Carolina", "北卡罗来纳州"}, {"North Dakota", "北达科他州"}, {"Ohio", "俄亥俄州"},
        {"Oklahoma", "俄克拉何马州"}, {"Oregon", "俄勒冈州"}, {"Pennsylvania", "宾夕法尼亚州"}, {"Rhode Island", "罗得岛州"},
        {"South Carolina", "南卡罗来纳州"}, {"South Dakota", "南达科他州"}, {"Tennessee", "田纳西州"}, {"Texas", "得克萨斯州"},
        {"Utah", "犹他州"}, {"Vermont", "佛蒙特州"}, {"Virginia", "弗吉尼亚州"}, {"Washington", "华盛顿州"},
        {"West Virginia", "西弗吉尼亚州"}, {"Wisconsin", "威斯康星州"}, {"Wyoming", "怀俄明州"}};
    auto it = m.find(s);
    return it == m.end() ? nullptr : it->second;
}

std::string Place::label() const {
    const std::string town = zh.empty() ? name : zh, land = country_zh.empty() ? country : country_zh;
    std::string s = town;
    if (cc == "US" && !state.empty()) {
        const char* st = us_state_zh(state);
        s += std::string(" · ") + (st ? st : state.c_str());
    }
    return land.empty() ? s : s + " · " + land;
}
std::string Place::label_en() const {
    std::string s = name;
    if (!state.empty()) s += ", " + state;
    if (!country.empty()) s += ", " + country;
    return s;
}

static int cell(double lat, double lon) { return int(std::floor(lat + 90)) * 360 + int(std::floor(lon + 180)); }

bool Places::load(const std::string& path, std::string& error) {
    std::string text;
    if (!platform::read_file(path, text, error)) return false;
    rows_.clear(); strings_.clear(); grid_.clear(); countries_.clear();
    strings_.reserve(text.size() / 2);
    auto keep = [&](const char* s, size_t n) { const uint32_t at = uint32_t(strings_.size()); strings_.append(s, n); strings_.push_back('\0'); return at; };
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        const char* line = text.c_str() + p;
        const size_t len = e - p;
        p = e + 1;
        if (!len) continue;
        // fields split on tabs
        const char* f[8];
        size_t fl[8];
        int n = 0;
        size_t s = 0;
        for (size_t i = 0; i <= len && n < 8; i++)
            if (i == len || line[i] == '\t') { f[n] = line + s; fl[n] = i - s; n++; s = i + 1; }
        if (line[0] == '#') {
            if (len > 2 && line[1] == 'C' && n >= 4) countries_[std::string(f[1], fl[1])] = {std::string(f[2], fl[2]), std::string(f[3], fl[3])};
            continue;
        }
        if (n < 6) continue;
        Row r;
        r.lat = float(std::atof(std::string(f[0], fl[0]).c_str()));
        r.lon = float(std::atof(std::string(f[1], fl[1]).c_str()));
        r.name = keep(f[2], fl[2]); r.zh = keep(f[3], fl[3]); r.state = keep(f[4], fl[4]);
        std::memset(r.cc, 0, 3);
        std::memcpy(r.cc, f[5], std::min<size_t>(2, fl[5]));
        grid_[cell(r.lat, r.lon)].push_back(uint32_t(rows_.size()));
        rows_.push_back(r);
    }
    if (rows_.empty()) { error = "no places in " + path; return false; }
    return true;
}

bool Places::nearest(double lat, double lon, Place& out, double max_km) const {
    const double rad = M_PI / 180, coslat = std::cos(lat * rad);
    double best = max_km;
    const Row* found = nullptr;
    // the cell and its eight neighbours: 30 km is less than one degree of latitude
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            auto it = grid_.find(cell(lat + dy, lon + dx));
            if (it == grid_.end()) continue;
            for (uint32_t i : it->second) {
                const Row& r = rows_[i];
                const double y = (r.lat - lat) * 111.2, x = (r.lon - lon) * 111.2 * coslat;
                const double d = std::sqrt(x * x + y * y);
                if (d < best) { best = d; found = &r; }
            }
        }
    if (!found) return false;
    out.name = str(found->name); out.zh = str(found->zh); out.state = str(found->state); out.cc = found->cc; out.km = best;
    auto c = countries_.find(out.cc);
    if (c != countries_.end()) { out.country = c->second.first; out.country_zh = c->second.second; }
    return true;
}

std::string find_places(const std::string& data_dir) {
    const std::string models = ai::find_models(data_dir);
    for (const std::string& d : {models, platform::exe_dir() + platform::native("/models"), data_dir + platform::native("/models")})
        if (!d.empty() && platform::exists(d + platform::native("/places.tsv"))) return d + platform::native("/places.tsv");
    return "";
}

}  // namespace kp
