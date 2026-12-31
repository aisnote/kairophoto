// poster.hpp — one photo as a small poster to share: the New Year's one ("2027" standing across the photo's lower edge).
// An HTML page (src/web/poster_newyear.html) of which KairoFrame draws one frame. The picture carries no metadata.
#pragma once
#include <string>
#include "core/analyze.hpp"
#include "core/library.hpp"
#include "json/json.hpp"

namespace kp {

struct PosterOptions {
    std::string lang = "zh";     // zh | en: the words the poster adds itself
    std::string caption;         // "": a wish in that language
    int year = 0;                // 0: the coming year from July on, else this one
    bool place = true;           // the town and the month, small
    bool brand = true;           // "KairoPhoto", small
};

// Writes the poster of a photo (4:5, 2160 x 2700, JPEG) to out; "": <catalogue>/posters/poster-<id>.jpg.
// {id, image, caption, year, place_shown, people}; throws std::runtime_error when it cannot be made.
json::Value make_poster(Library& lib, int64_t id, const PosterOptions& o, const Tools& tools, std::string out = "");

// What an assistant needs to write a caption, without making anything: a reduced copy of the photo without metadata
// (image), when and where it was taken, what it shows: {id, image, taken, place, place_en, labels, people}
json::Value prepare_poster(Library& lib, int64_t id, const Tools& tools);

}  // namespace kp
