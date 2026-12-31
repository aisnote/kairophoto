// poster.hpp — one photo as a New Year's poster to share, in one of six templates. Five are frames (poster_frames.html):
// the photo whole and untouched, every word below it. In the sixth, "window" (poster_newyear.html), the year stands across
// the photo's lower edge. HTML pages of which KairoFrame draws one frame. The picture carries no metadata.
#pragma once
#include <string>
#include "core/analyze.hpp"
#include "core/library.hpp"
#include "json/json.hpp"

namespace kp {

struct PosterTemplate { const char* id; const char* zh; const char* en; };
constexpr PosterTemplate kPosterTemplates[] = {{"night", "夜空", "Night"}, {"red", "红金", "Red and gold"}, {"palette", "取色", "Palette"},
                                               {"polaroid", "拍立得", "Instant"}, {"blank", "留白", "Blank"}, {"window", "数字窗", "Window"}};

struct PosterOptions {
    std::string tmpl = "night";  // one of kPosterTemplates
    std::string lang = "zh";     // zh | en: the words the poster adds itself
    std::string caption;         // "": a line that suits the photo (wishes.hpp)
    int year = 0;                // 0: the coming year from July on, else this one
    bool place = true;           // the town and the month, small
    bool brand = true;           // "KairoPhoto", small
};

// Writes the poster of a photo (JPEG, 2160 wide; its height 2160 to 2880 by the photo's shape, 2700 for "window") to out;
// "": <catalogue>/posters/poster-<id>-<template>.jpg. {id, image, template, caption, year, place_shown, people}; throws std::runtime_error when it cannot be made.
json::Value make_poster(Library& lib, int64_t id, const PosterOptions& o, const Tools& tools, std::string out = "");

// What an assistant needs to write a caption, without making anything: a reduced copy of the photo without metadata
// (image), when and where it was taken, what it shows, and the
// lines kairophoto itself would choose: {id, image, taken, place, place_en, labels, people, lines, lines_en}
json::Value prepare_poster(Library& lib, int64_t id, const Tools& tools);

}  // namespace kp
