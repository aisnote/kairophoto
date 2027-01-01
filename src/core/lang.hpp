// lang.hpp — the program's side of src/web/lang.js: zh, tw (Traditional Chinese), ja, en.
#pragma once
#include <string>

namespace kp {
std::string lang_js();                              // lang_tw.js, lang_ja.js and lang.js in one: for the page and KairoFrame's pages
std::string lang_or_zh(const std::string& lang);    // one of the four; anything else: zh
bool known_lang(const std::string& lang);
std::string html_lang(const std::string& lang);     // "zh-CN", "zh-TW", "ja", "en"
std::string trad(const std::string& zh);            // simplified to traditional
// a place by its two names in the catalogue ("京都 · 京都府 · 日本", "Kyoto, Kyoto, Japan"); en: joined by ", ", else by " · "
std::string place_text(const std::string& lang, const std::string& zh, const std::string& en);
std::string say(const std::string& lang, const std::string& zh, const std::string& en, const std::string& ja);
// A page for KairoFrame names its typefaces as Google Fonts does; those that come with kairophoto (fonts: models/fonts) are
// put into dir/fonts and declared, the language's own in place of the Chinese ones: nothing to fetch, and right for it.
// dir "": only declared (a page served beside them).
void own_fonts(std::string& html, const std::string& lang, const std::string& fonts, const std::string& dir);
void link_file(const std::string& from, const std::string& to);   // a hard link where the disk allows it, else a copy
}  // namespace kp
