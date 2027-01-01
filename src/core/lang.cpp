// lang.cpp — see lang.hpp.
#include "core/lang.hpp"
#include <algorithm>
#include <filesystem>
#include <unordered_map>
#include <vector>
#include "platform/platform.hpp"

namespace kp {
extern const char* kLangJs;
extern const char* kLangJaJs;
extern const char* kLangTwJs;

namespace {
size_t char_len(unsigned char c) { return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; }
std::vector<std::string> split(const std::string& s, const std::string& sep) {
    std::vector<std::string> v;
    size_t p = 0;
    for (size_t e; (e = s.find(sep, p)) != std::string::npos; p = e + sep.size()) v.push_back(s.substr(p, e - p));
    v.push_back(s.substr(p));
    return v;
}
struct Tables {
    std::unordered_map<std::string, std::string> chars, japanese, places, phrases;
    std::unordered_map<std::string, std::pair<std::string, std::string>> lands;
    size_t longest = 0;
    Tables() {
        const std::string js = kLangTwJs;
        auto line = [&](const std::string& name) {
            const std::string head = "\n" + name + ": \"";
            const size_t a = js.find(head);
            if (a == std::string::npos) return std::string();
            return js.substr(a + head.size(), js.find('"', a + head.size()) - a - head.size());
        };
        auto pairs = [](const std::string& s, auto& m) {
            for (size_t p = 0; p < s.size();) {
                const size_t a = char_len(static_cast<unsigned char>(s[p]));
                if (p + a >= s.size()) break;
                const size_t b = char_len(static_cast<unsigned char>(s[p + a]));
                m[s.substr(p, a)] = s.substr(p + a, b);
                p += a + b;
            }
        };
        pairs(line("chars"), chars);
        pairs(line("japanese"), japanese);
        places = chars;
        pairs(line("places"), places);
        for (auto& x : split(line("phrases"), "|")) {
            const auto v = split(x, "=");
            if (v.size() == 2) { phrases[v[0]] = v[1]; longest = std::max(longest, v[0].size()); }
        }
        for (auto& x : split(line("lands"), "|")) {
            const auto v = split(x, "=");
            if (v.size() == 3) lands[v[0]] = {v[1], v[2]};
        }
    }
};
const Tables& tables() { static const Tables t; return t; }
std::string each(const std::string& s, const std::unordered_map<std::string, std::string>& m) {
    std::string o;
    for (size_t p = 0; p < s.size();) {
        const std::string c = s.substr(p, char_len(static_cast<unsigned char>(s[p])));
        const auto i = m.find(c);
        o += i == m.end() ? c : i->second;
        p += c.size();
    }
    return o;
}
}  // namespace

std::string lang_js() { return std::string(kLangTwJs) + kLangJaJs + kLangJs; }
bool known_lang(const std::string& l) { return l == "zh" || l == "tw" || l == "ja" || l == "en"; }
std::string lang_or_zh(const std::string& l) { return known_lang(l) ? l : "zh"; }
std::string html_lang(const std::string& l) { return l == "en" ? "en" : l == "ja" ? "ja" : l == "tw" ? "zh-TW" : "zh-CN"; }

std::string trad(const std::string& s) {
    const Tables& t = tables();
    std::string o;
    for (size_t p = 0; p < s.size();) {
        const size_t one = char_len(static_cast<unsigned char>(s[p]));
        size_t n = std::min(t.longest, s.size() - p);
        for (; n > one; n--) {
            const auto i = t.phrases.find(s.substr(p, n));
            if (i != t.phrases.end()) { o += i->second; break; }
        }
        if (n > one) { p += n; continue; }
        const auto i = t.chars.find(s.substr(p, one));
        o += i == t.chars.end() ? s.substr(p, one) : i->second;
        p += one;
    }
    return o;
}

std::string place_text(const std::string& lang, const std::string& zh, const std::string& en) {
    if (lang == "en") return en.empty() ? zh : en;
    if (lang == "zh" || zh.empty()) return zh.empty() ? en : zh;
    const auto e = split(en, ", ");
    const std::string& land = e.back();
    const auto known = tables().lands.find(land);
    std::vector<std::string> p = split(zh, " · ");
    const bool own = land == "Japan" || land == "China" || land == "Taiwan" || land == "Hong Kong" || land == "Macao";
    if (lang == "ja" && !own && !en.empty()) p = e;
    else for (auto& x : p) { x = each(x, tables().places); if (lang == "ja") x = each(x, tables().japanese); }
    if (known != tables().lands.end()) p.back() = lang == "ja" ? known->second.second : known->second.first;
    std::string o;
    for (auto& x : p) o += (o.empty() ? "" : " · ") + x;
    return o;
}

std::string say(const std::string& lang, const std::string& zh, const std::string& en, const std::string& ja) {
    return lang == "en" ? en : lang == "ja" ? ja : lang == "tw" ? trad(zh) : zh;
}

void link_file(const std::string& from, const std::string& to) {
    namespace fs = std::filesystem;
    const fs::path a(std::u8string(from.begin(), from.end())), b(std::u8string(to.begin(), to.end()));
    std::error_code ec;
    fs::remove(b, ec);
    fs::create_hard_link(a, b, ec);
    if (ec) fs::copy_file(a, b, fs::copy_options::overwrite_existing);
}

void own_fonts(std::string& html, const std::string& lang, const std::string& fonts, const std::string& dir) {
    const std::string tail = lang == "tw" ? "-tc" : lang == "ja" ? "-ja" : "";
    struct Face { const char* family; std::string file; const char* style; };
    const Face faces[] = {{"Noto Serif SC", "song" + tail, "normal"}, {"Noto Sans SC", "hei" + tail, "normal"}, {"Ma Shan Zheng", "brush" + tail, "normal"},
                          {"Long Cang", tail.empty() ? "longcang" : "pen" + tail, "normal"}, {"Bodoni Moda", "bodoni", "normal"}, {"Bodoni Moda", "bodoni-i", "italic"},
                          {"Anton", "anton", "normal"}, {"Caveat", "pen", "normal"}};
    std::string css;
    for (auto& f : faces) {
        const std::string from = fonts + platform::native("/") + f.file + ".woff2";
        if (fonts.empty() || html.find("\"" + std::string(f.family) + "\"") == std::string::npos || !platform::exists(from)) continue;
        if (!dir.empty() && css.empty() && !platform::make_dirs(dir + platform::native("/fonts"))) return;
        if (!dir.empty()) link_file(from, dir + platform::native("/fonts/") + f.file + ".woff2");
        css += "  @font-face { font-family: \"" + std::string(f.family) + "\"; src: url(fonts/" + f.file + ".woff2) format(\"woff2\"); font-weight: 100 900; font-style: " + f.style + "; }\n";
    }
    const size_t p = html.find("<style>\n");
    if (p != std::string::npos) html.insert(p + 8, css);
}
}  // namespace kp
