// films.hpp — the journey films of the web page: made one after the other in the background, kept with what they were made
// from until deleted. In <catalogue>/journey/: <id>.mp4, .png, .jpg (its picture), .json (this record),
// .journey (the stops and photos it was made from), and while it is
// made the folder <id>/ with the parts finished so far: a film that was being made when the program ended goes on from there.
#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include "core/journey.hpp"

namespace kp {

// From a request: {months | from, to ("2021-03"), all, min, max, show_home, with_people}
JourneyOptions journey_options(const json::Value& b);

class FilmStore {
public:
    // music_file: the file of a film's music ("own": the person's), "" when there is none
    FilmStore(Library& lib, const Tools& tools, std::function<std::string(const std::string&)> music_file);
    ~FilmStore();                                // stops what is being made; it goes on at the next start

    // newest first: [{id, title, options, state (queued, making, done, failed, stopped), stage (choosing, rendering, sound),
    //  part, parts, made_s (seconds of film rendered), error, created_ms, started_ms, finished_ms, now_ms, seconds, stops,
    //  cities, countries, years_text, bytes, video, poster, thumb}]. video: also there while a new version of it is made
    json::Value list();
    json::Value get(const std::string& id);      // with places[{place, place_en, start, pictures}]; null: none
    int64_t count();
    // options: as journey_options(), and lang, size, photos, photo_seconds, music, sounds
    json::Value add(const json::Value& options);
    // ending {text ("": chosen here), style, template, off}: another ending for a film that is there, the rest of it untouched.
    // stop: what is done is kept; go_on: a stopped or failed one from where it was; remake: with today's photos, the film
    // there stays until the new one is ready; rename {title}; delete: for good. Throws std::runtime_error.
    json::Value endings(const std::string& id, const std::string& style);        // {facts, lines[]}
    // how it can open and close: {styles[{style, opening, closing}] (what each says: bookends.cpp), closing (without an opening), now {opening, closing}}
    json::Value bookends(const std::string& id);
    std::string ending_file(const std::string& id, const std::string& name);      // the preview's index.html, data.js, world.js; "": none
    json::Value act(const std::string& id, const std::string& action, const json::Value& body);

private:
    void work();
    void make(const std::string& id);
    void save(const std::string& id);            // mu_ held
    json::Value shown(const std::string& id);    // mu_ held
    json::Value journey_of(const std::string& id);          // the stops a film was made from; null: not kept
    void remove_files(const std::string& id);
    std::string at(const std::string& id, const std::string& ext = "") const { return dir_ + id + ext; }

    Library& lib_;
    const Tools& tools_;
    std::function<std::string(const std::string&)> music_file_;
    std::string dir_;
    std::mutex mu_;
    std::condition_variable cv_;
    std::map<std::string, json::Value> films_;
    std::string current_;                        // the one being made
    std::atomic<bool> stop_{false};              // ends the one being made
    bool quit_ = false;
    std::thread th_;
};

}  // namespace kp
