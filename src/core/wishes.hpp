// wishes.hpp — a line of verse for a photo, chosen on this computer: what the photo shows (its CLIP embedding, made by the
// scan) is compared with some fifty scenes, each with a few lines written for it (wishes.cpp).
#pragma once
#include <string>
#include "core/library.hpp"
#include "json/json.hpp"

namespace kp {
// {scenes[{scene, share}], lines[]}: the lines that suit the photo, best first, then some that suit any. place: lines
// that name the photo's town may be among them. A photo the AI has not looked at gets the general ones.
json::Value photo_wishes(Library& lib, int64_t id, const std::string& lang, bool place);
}  // namespace kp
