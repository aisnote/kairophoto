// journey.hpp — the journey film: where the pictures of the last years were taken, stop after stop, as a short video
// (an animated map: the route drawn from place to place, the year, each stop's name, dates and a few of its photos).
//
// journey() works out the stops from the catalogue; write_journey_project() writes them as an HTML project (the
// Hyperframes format: index.html, assets/) that KairoFrame renders to MP4 (render_journey()).
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>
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
    bool all = false;            // every stop, of every trip (max_stops is not looked at): a long film
    bool hide_home = true;       // where one lives (each year: the place of most days with pictures) is not a stop
    int picks = 3;               // photos shown at each stop
    bool no_people = true;       // only photos with nobody in them (no face found, not of people; looked at by the AI)
    std::function<void(int, int)> progress;       // stops whose photos are chosen, of how many
    std::atomic<bool>* stop = nullptr;
};

// {from, to (YYYY-MM-DD), years_text, stops[{place, place_en, country, lat, lon, start, end, pictures, picks[ids]}],
//  homes[{year, place, place_en}], home_hidden, no_people, found (stops before the cut), pictures (camera pictures in the time),
//  located (of them with a place), cities, countries}
json::Value journey(Library& lib, const JourneyOptions& o);

// What the way adds up to: {stops, cities, countries, years_text (of the first and the last stop), years (between them), km (stop to stop, in
// straight lines), first, last, north, south, top {place, place_en, lat}, top_times,
// new_year (the coming one from July on, else this one)}
json::Value journey_facts(const json::Value& journey);
// Lines that sum it up, those that say most about this way first. style: poetic ("" too), plain, playful, family, newyear
std::vector<std::string> journey_endings(const json::Value& facts, const std::string& lang, const std::string& style);
struct EndingLine { const char* kind; std::string style; const char* text; };
const std::vector<EndingLine>& japanese_endings();       // lines_ja.cpp

// How a film opens and closes, before its first moment and after its last (bookends.js draws what these say; bookends.cpp): a
// globe that comes down onto the film's map, and at the end the map folding back into the globe. By fixed rules, the same each time.
inline constexpr double kOpeningSeconds = 6.2, kClosingSeconds = 5.6;
inline constexpr const char* kOpenings[] = {"globe", "twist"};         // twist: the trip around the world that stayed in one country
bool journey_loops(const json::Value& journey);                        // it ends near where it began
std::vector<std::string> journey_openings(const json::Value& journey, const std::string& lang);      // those that fit it, the safest first
// one that does not fit: "globe". own (style "own"): words of one's own in place of the rules' (own_bookend())
json::Value journey_opening(const json::Value& journey, const std::string& lang, const std::string& style, const json::Value& own = {});
json::Value journey_closing(const json::Value& journey, const std::string& lang, const std::string& opening, bool new_year, bool brand, const json::Value& opening_own = {}, const json::Value& own = {});
// What a person, or an agent for them, writes (.claude/skills/journey-opening): checked, and only what may be set: opening {tag, board
// {before, after, levels[2..3]}, cities[{name, lat, lon}] (2 to 5), big}, closing {tag, board {before, after, levels[2]}, line}. Throws, saying what is wrong
json::Value own_bookend(const json::Value& own, bool closing);

struct JourneyFilm {
    std::string lang = "zh";     // zh | tw | ja | en
    int width = 1080, height = 1920;
    double seconds = 0;          // 0: from the number of stops (about 2.5 s a stop)
    bool photos = true;          // the stops' photos on cards
    double photo_seconds = 3;    // how long the photos stay whole at a stop (the place alone before, their fading after)
    bool brand = true;           // "KairoPhoto" at the end
    std::string ending;          // the line that sums the way up at the end ("": only the numbers)
    std::string ending_template = "star";         // one of ending.js's (kEndings), or of one's own (own_endings())
    std::string opening, closing;                 // one of kOpenings, "globe"; "own": the words below; "": none
    json::Value opening_own, closing_own;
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

// Makes the film: rendered by KairoFrame a few stops at a time, each part with its own photos only (so a film of hundreds
// of stops takes no longer a minute of film than a short one), the parts joined, the sound mixed here (music shorter than
// the film is played again). The parts are made in the folder work and found there again: a film that was stopped goes on,
// with the same journey and film. poster: a picture of the last frame (PNG, and a small .jpg beside it; "": none).
struct FilmProgress { int part = 0, parts = 0; double made = 0, fresh = 0, seconds = 0; bool sound = false; };   // made: seconds of film there; fresh: of them by this run
bool make_film(Library& lib, const json::Value& journey, const JourneyFilm& film, const Tools& tools, const std::string& work, const std::string& out,
               const std::string& poster, const std::function<void(const FilmProgress&)>& progress, const std::atomic<bool>* stop, double& seconds, std::string& error,
               const struct FilmBefore* before = nullptr);
// An earlier film of the same journey and options but for how it opens, ends or closes: only what is new is made, the rest is
// taken from it as it is. opening, closing: how long its own are (0: none).
struct FilmBefore { std::string file; double opening = 0, closing = 0; bool new_opening = false, new_ending = false, new_closing = false; };

// How an ending can look: ending.js's, and one's own: <catalogue>/journey/endings/<id>.js, the first line
// "// KairoPhoto ending: <id> | <Chinese name> | <English name>" (.claude/skills/journey-ending/templates.md)
struct EndingLook { std::string id, zh, en, file; };
inline const EndingLook kEndings[] = {{"star", "星图", "Starmap", ""}, {"letter", "信笺", "Letter", ""}, {"credits", "电影字幕", "Credits", ""}, {"numbers", "数字", "Numbers", ""}, {"newyear", "新年烟花", "New Year", ""}};
std::string own_endings_dir(Library& lib);
std::vector<EndingLook> own_endings(Library& lib);
bool known_ending(Library& lib, const std::string& id);
// A picture of an ending (JPEG, "": none), `at` seconds after the route is there; photos are not in it. False, with `error` (and the picture, which says what is
// wrong), when the template fails
bool bookend_picture(Library& lib, const json::Value& journey, const JourneyFilm& film, bool closing, double at, const std::string& out, std::string& error);      // the same of the opening or the closing, `at` seconds into it
bool ending_picture(Library& lib, const json::Value& journey, const JourneyFilm& film, double at, const std::string& out, std::string& error);

// The ending as a page of its own, played in a browser (the preview; its parts are asked for beside it): index.html, and
// assets/data.js. window.kpEnding({text, template}) shows another one at once.
std::string ending_page(Library& lib, const JourneyFilm& film);
std::string ending_data(const json::Value& journey, const JourneyFilm& film);
std::string world_js(Library& lib);

}  // namespace kp
