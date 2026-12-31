// journey.hpp — the journey film: where the pictures of the last years were taken, stop after stop, as a short video
// (an animated map: the route drawn from place to place, the year, each stop's name, dates and a few of its photos).
//
// journey() works out the stops from the catalogue; write_journey_project() writes them as an HTML project (the
// Hyperframes format: index.html, assets/) that KairoFrame renders to MP4 (render_journey()).
#pragma once
#include <string>
#include "core/analyze.hpp"
#include "core/library.hpp"
#include "json/json.hpp"

namespace kp {

struct JourneyOptions {
    int months = 60;             // the last N months up to today (when from is empty)
    std::string from, to;        // or whole months, both included: "2021-03" (or "2021": from January, to December); to
                                 // empty: up to this month
    int min_photos = 10;         // a stop with fewer pictures is left out
    int max_stops = 0;           // stops at most (0: 6 + 2 a year, at most 24: 16 for 5 years): whole trips (up to 8 stops
                                 // each), every year's largest first, then by size
    bool hide_home = true;       // where one lives (each year: the place of most days with pictures) is not a stop
    int picks = 3;               // photos shown at each stop
    bool no_people = true;       // only photos with nobody in them (no face found, not of people; looked at by the AI)
};

// {from, to (YYYY-MM-DD), years_text, stops[{place, place_en, country, lat, lon, start, end, pictures, picks[ids]}],
//  homes[{year, place, place_en}], home_hidden, no_people, found (stops before the cut), pictures (camera pictures in the time),
//  located (of them with a place), cities, countries}
json::Value journey(Library& lib, const JourneyOptions& o);

struct JourneyFilm {
    std::string lang = "zh";     // zh | en
    int width = 1080, height = 1920;
    double seconds = 0;          // 0: from the number of stops (about 2.5 s a stop)
    bool photos = true;          // the stops' photos on cards
    double photo_seconds = 3;    // how long the photos stay whole at a stop (the place alone before, their fading after)
    bool brand = true;           // "KairoPhoto" at the end
    std::string music;           // an audio file played under the film, faded in and out ("": none)
    bool sounds = true;          // a soft whoosh for each flight, a soft pop for each photo (models/sounds)
};

// The music that comes with kairophoto (models/music/music.tsv: id, file, title, English title, mood, English mood,
// author, where its licence is stated): [{id, title, title_en, mood, mood_en, author, license}]
json::Value journey_music(Library& lib);
// The file of a music by its id, or a file path as it is; "" when there is no such music or file
std::string journey_music_file(Library& lib, const std::string& id_or_path);

// Writes dir/index.html and dir/assets/ (the data, the world map, each photo's large picture, made when missing).
// The film's length in seconds, or -1 with `error` set.
double write_journey_project(Library& lib, const json::Value& journey, const JourneyFilm& film, const Tools& tools,
                             const std::string& dir, std::string& error);

// KairoFrame: on PATH, beside this program, or where its installer puts it; "" when it is not installed
std::string find_kairoframe();
// Renders the project in dir to out (MP4) and a picture of its last frame to poster (PNG; "" for none). False with
// `error` set when KairoFrame is missing or fails.
bool render_journey(const std::string& dir, const std::string& out, const std::string& poster, double seconds, std::string& error);

}  // namespace kp
