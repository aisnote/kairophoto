// wishes.hpp — a line of verse for a photo, chosen on this computer: what the photo shows (its CLIP embedding, made by the
// scan) is compared with some fifty scenes, each with a few lines written for it (wishes.cpp).
#pragma once
#include <map>
#include <string>
#include <vector>
#include "core/library.hpp"
#include "json/json.hpp"

namespace kp {
// {scenes[{scene, share}], lines[]}: the lines that suit the photo, best first, then some that suit any. place: lines
// that name the photo's town may be among them. A photo the AI has not looked at gets the general ones.
// new_year false: lines for any day of the year (those that speak of the New Year left out, everyday.cpp's added).
json::Value photo_wishes(Library& lib, int64_t id, const std::string& lang, bool place, bool new_year = true);

struct EverydayLines { std::vector<const char*> zh, en; };
const std::map<std::string, EverydayLines>& everyday_lines();   // by scene
const std::map<std::string, std::vector<const char*>>& japanese_lines();   // by scene; "": any photo; "{p}": with its town
}  // namespace kp
