// library.hpp — the catalogue: one SQLite database (files, roots, groups, the trash log) and the thumbnails beside it.
// The photos and videos themselves are only read, never moved, except by trash() and restore() on request.
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "core/db.hpp"
#include "json/json.hpp"

namespace kp {
class Places;

// Raised when the analysis changes: files analysed by an older version are analysed again by the next scan.
constexpr int kAnalysisVersion = 3;
// Raised when the AI analysis changes (models, labels): files are looked at again by the next `ai` pass.
constexpr int kAiVersion = 3;
// Raised when places are named differently (2: a US place with its state): every place is named again, once.
constexpr int kPlacesVersion = 2;

enum Flag : uint32_t {
    kScreenshot = 1u << 0,
    kSelfie = 1u << 1,
    kBlurry = 1u << 2,
    kDark = 1u << 3,
    kOverexposed = 1u << 4,
    kTiny = 1u << 5,
    kShortVideo = 1u << 6,
    kNoDate = 1u << 7,          // no date in the file: its time is the file's modification time
    kPeople = 1u << 8,          // later: from the face detector
    kLandscape = 1u << 9,
    kDocument = 1u << 10,
    kNoCamera = 1u << 11,       // no camera in its metadata: saved from an app or the web, or edited
    kFood = 1u << 12,
    kPet = 1u << 13,
};
// the flags the AI pass sets (a scan leaves them as they are; the AI pass replaces them)
constexpr uint32_t kAiFlags = kPeople | kLandscape | kDocument | kFood | kPet;
// The one category a file is listed under, from its flags: screenshot, selfie, people, document, food, pet, landscape,
// saved (no camera), else photo or video.
std::string category_of(uint32_t flags, const std::string& kind);
struct FlagName { uint32_t bit; const char* name; };
inline const FlagName kFlagNames[] = {{kScreenshot, "screenshot"}, {kSelfie, "selfie"}, {kBlurry, "blurry"}, {kDark, "dark"}, {kOverexposed, "overexposed"},
                                      {kTiny, "tiny"}, {kShortVideo, "short_video"}, {kNoDate, "no_date"}, {kPeople, "people"},
                                      {kLandscape, "landscape"}, {kDocument, "document"}, {kNoCamera, "no_camera"},
                                      {kFood, "food"}, {kPet, "pet"}};

// What one scan finds out about a file.
struct FileInfo {
    int64_t id = 0, root_id = 0;
    std::string path, rel, ext, kind;                 // kind: "photo" or "video"
    uint64_t size = 0;
    int64_t mtime = 0;
    int64_t created = 0;                              // when it was written to this disk (ms); 0: not known
    std::string hash;                                // xxh3-128 of the whole file (photos); of its size, start, middle and end (videos)
    int width = 0, height = 0;                        // as shown (orientation applied)
    double duration = 0;                              // seconds, videos
    int64_t taken = 0;                                // the time it was taken, local wall time as seconds since 1970
    std::string taken_text;                           // "2024-12-01 16:20:34"
    double lat = 0, lon = 0;
    bool has_gps = false;
    std::string make, model, lens, software;
    uint64_t phash = 0, dhash = 0;
    double sharpness = 0, brightness = 0, dark_frac = 0, bright_frac = 0;
    uint32_t flags = 0;
    std::string category;                             // screenshot, selfie, saved (no camera), photo, video (people, landscape, document later)
    std::string thumb;                                // key of the thumbnail (the content hash)
    std::string status = "ok", error;                 // ok | error
    int64_t reused_from = 0;                          // its content was already in the catalogue: that file's analysis was taken
};

// What the AI pass finds out about a file.
struct AiInfo {
    int64_t id = 0;
    int faces = 0;
    double face_area = 0;                             // the largest face's share of the picture
    std::string embedding;                            // 4-byte float scale + 512 signed bytes (the CLIP embedding)
    std::string labels;                               // JSON: {"people":0.71, "landscape":0.08, ...}
    uint32_t flags = 0;                               // the whole flags after the pass
    std::string category;
    std::string error;
};
struct AiTodo { int64_t id; std::string thumb, kind; uint32_t flags; };

// Raised when finding or describing faces changes: their faces are found again by the next `ai` pass.
constexpr int kFaceVersion = 1;
struct FaceTodo { int64_t id; std::string path, ext, thumb, kind; double duration; };
// Cosine similarity of a face with a person's mean face from which it is counted as that person's. Measured on 1042 LFW
// photos (80 people with 6 to 12 photos, 300 with one; tools: scratch calibration): two faces of one person score 0.71
// (median; 5% under 0.50), of two people 0.01 (99.9% under 0.34, none above 0.55). Clustered with these two
// thresholds, pairs of faces put together are right 100.0% of the time and 98.3% of the pairs that belong together are.
constexpr float kSamePerson = 0.50f;
struct FaceRow { float x, y, w, h, conf; std::string emb, crop; };    // the box in parts of the picture; emb packed (pack())
struct FaceSave { int64_t file_id; std::vector<FaceRow> faces; std::string error; };   // error: why its faces could not be looked for
// a float vector as 4 bytes of scale and one signed byte a number (CLIP and face descriptions)
std::string pack(const std::vector<float>& v);
std::vector<float> unpack(const std::string& packed);

struct GroupRow { int64_t id; std::string kind; std::vector<int64_t> files; int64_t best; };

class Library {
  public:
    // data: the folder of the database and the thumbnails (platform::data_dir() unless given)
    explicit Library(const std::string& data);
    ~Library();
    Db& db() { return *db_; }
    const std::string& data() const { return data_; }
    std::string thumb_path(const std::string& key) const;   // data/thumbs/ab/<key>.webp
    std::string preview_path(const std::string& key) const; // data/previews/ab/<key>.webp

    int64_t root_id(const std::string& root);               // added when new
    std::vector<std::pair<int64_t, std::string>> roots();

    // What the catalogue knows of the files under a root: path key -> (id, size, mtime, version, status)
    struct Known { int64_t id, size, mtime; int version; std::string status; int64_t created; };
    std::unordered_map<std::string, Known> known(int64_t root_id);
    // the creation times of unchanged files (a scan finds them in the listing): (id, created ms)
    void set_created(const std::vector<std::pair<int64_t, int64_t>>& id_created);

    void save(const std::vector<FileInfo>& batch);          // one transaction
    // A file whose content (hash and size) the catalogue already holds, analysed by this version: that file's analysis is
    // taken (picture details, features, flags, thumbnail) and true returned; save() then takes its AI results too. The
    // content is read once (for the hash); nothing is decoded or looked at again. False: analyse it.
    bool reuse_analysis(FileInfo& f);
    std::vector<AiTodo> ai_todo();                          // files the AI pass has not looked at (or did so with an older version)
    void save_ai(const std::vector<AiInfo>& batch);
    int64_t ai_done();                                      // files with an embedding
    // files most like a CLIP embedding (text or picture): {files:[... "score"]}, best first; `filter` as for query()
    json::Value search(const std::vector<float>& embedding, const json::Value& filter, int limit);
    void touch_seen(const std::vector<int64_t>& ids, int64_t scan_ms);
    int mark_missing(int64_t root_id, int64_t scan_ms);
    // takes the files under a folder out of the catalogue, with their faces (their thumbnails: prune_thumbs())
    int64_t forget_under(const std::string& dir);
    int64_t forget_appledouble();                           // the macOS "._" companion files: out of the catalogue
    // HEIC files with coordinates in the catalogue (id, path): before the fix of 2026-12 one with none in its EXIF could get
    // stray ones; clear_gps takes the coordinates and the place off such files
    std::vector<std::pair<int64_t, std::string>> heic_with_gps();
    int64_t clear_gps(const std::vector<int64_t>& ids);
    int64_t prune_thumbs();                                 // thumbnails and previews no file uses any more: deleted     // files of the root not seen by the scan that started at scan_ms

    // duplicates and suggestions over the whole catalogue (classify.cpp); returns the number of groups
    int regroup();

    // settings kept in the database (trash folder, web token)
    std::string setting(const std::string& key, const std::string& fallback = "");
    void set_setting(const std::string& key, const std::string& value);

    // queries (the command line and the web page): a filter as JSON {category, flag, group, suggest, status, q, from, to,
    // kind, sort, limit, offset}; returns {total, files:[...]}
    json::Value query(const json::Value& filter);          // with "tiny": each file's tiny picture too (see tiny())
    // How many files of a filter each month holds, in the filter's order (taken: newest first, oldest: oldest first):
    // {months:[{month:"2024-12", count}]}; other orders: {months:[]} (no months to show)
    json::Value timeline(const json::Value& filter);
    // A picture of about 32 pixels made from the thumbnail (a few hundred bytes of WebP): shown, blurred, while scrolling
    // fast, before the thumbnail. Made once and kept in the catalogue. "" when there is no thumbnail.
    std::string tiny(int64_t id);
    // makes the tiny pictures still missing (the web server, in the background); returns how many
    int64_t make_tinies(std::atomic<bool>* stop);
    json::Value file(int64_t id);
    json::Value groups(const std::string& kind, int limit, int offset);   // kind: exact | similar | "" both
    // events: pictures taken close together in time (and place), newest first; those of at least min_count files
    json::Value events(int limit, int offset, int min_count);
    json::Value places(int limit);                          // the places of the pictures, most pictures first

    // faces and people (faces.cpp)
    std::string face_path(const std::string& key) const;    // data/faces/ab/<key>.webp: the aligned face, 128 x 128
    std::vector<FaceTodo> face_todo();                      // photos with faces whose faces were not described yet
    void save_faces(const std::vector<FaceSave>& batch);
    // each face not yet given to a person goes to the person it looks most like, or starts a new one; persons that look
    // alike are merged (never two named ones). Returns the persons in at least two pictures.
    int cluster_faces();
    // persons in at least min_files pictures (named ones always), most pictures first: {persons, list[{person, name,
    // files, faces, cover, hidden}]}
    json::Value persons(int min_files, bool with_hidden);
    void name_person(int64_t id, const std::string& name);
    void hide_person(int64_t id, bool hidden);
    void merge_persons(int64_t from, int64_t into);
    void remove_face(int64_t face_id);                      // "not this person": the face belongs to nobody from now on
    std::string face_crop(int64_t face_id);                 // the key of its picture, "" when there is none
    json::Value stats();

    // The program's own log of what went wrong (errors.cpp): <data>/logs/kairophoto.log, one line each, tab separated:
    // time, step (scan, ai, faces, web, trash, copies, empty-trash), where (a path, a file "#id" or a page address), what.
    // Kept under 5 MB (the older half goes to kairophoto.1.log). Never throws.
    void log(const std::string& step, const std::string& where, const std::string& what);
    std::string log_path() const;
    // Where things went wrong, grouped by cause with a plain explanation and examples (errors.cpp): files that cannot be
    // read, files gone, the AI's and the face pass's failures, and the log since since_ms. {unreadable, missing, ai, log}
    json::Value errors(int64_t since_ms, int examples);

    // Moves files to the trash folder (keeping their path below their root), or back. Each result: {id, ok, path, error}.
    // regroup_after: false when the caller regroups once at the end (trash_copies)
    json::Value trash(const std::vector<int64_t>& ids, bool dry_run, bool regroup_after = true);
    json::Value restore(const std::vector<int64_t>& ids, bool dry_run);

    // Every extra exact copy to the trash at once (cleanup.cpp). Of each set of files with the same content (also inside
    // a group of near duplicates; folders and accounts do not matter) the one written to the disk first stays
    // (first_copy(), with the creation times read from the disk then); any other copy moves only once it is shown to be truly redundant, then and
    // there: the kept one is on disk, outside the trash folder, is another file on disk (not the same one through another
    // path or a hard link) and has the very same bytes (both read through and compared). Anything in doubt stays.
    // Sets after the id `after` (a set's first id), in order, until budget_ms has passed (the page calls again with `next`).
    // dry_run: what there is to move, from the catalogue alone (nothing read, nothing moved).
    // {groups, files, bytes, checked, moved, moved_bytes, skipped[{id, path, error}], next (0: no group left)}
    // regroup_after: false when the caller goes on with the next sets and regroups once at the end (the server's job)
    json::Value trash_copies(bool dry_run, int64_t after, int64_t budget_ms, bool regroup_after = true);
    // Deletes files in the trash for good (cleanup.cpp): only those the catalogue moved there, while they are still inside
    // the trash folder. all=false: only redundant copies, those of which an identical file is still kept outside the
    // trash (in the catalogue, on disk, another file, the same bytes: checked again before each deletion).
    // dry_run: counts from the catalogue ("copies": with a twin of the same content hash). Files after the id `after`.
    // {files, bytes, copies, copies_bytes, checked, deleted, deleted_bytes, skipped[{id, path, error}], next}
    json::Value empty_trash(bool all, bool dry_run, int64_t after, int64_t budget_ms);

    std::mutex& lock() { return mu_; }                      // one writer at a time inside this process
  private:
    std::string setting_unlocked(const std::string& key, const std::string& fallback = "");
    void add_column(const char* table, const char* column, const char* type);
    // the WHERE of a filter (query(), timeline()), its values to bind: (0 text | 1 integer, value)
    static std::string where_of(const json::Value& f, std::vector<std::pair<int, std::string>>& binds);
    std::string tiny_unlocked(int64_t id, const std::string& thumb);
    // after regroup (events.cpp): the place of each picture with GPS, then the events
    void assign_places_unlocked();
    void regroup_events_unlocked();
    std::unique_ptr<Places> places_;
    bool places_tried_ = false;
    // the embeddings, kept in memory for search: rebuilt when emb_gen_ changes (every save)
    struct Emb { int64_t id; float scale; std::vector<int8_t> v; };
    std::vector<Emb> embs_;
    int64_t emb_gen_ = 1, embs_gen_ = 0, embs_seen_ = -1;      // embs_seen_: SQLite's data_version then: another connection (a scan) wrote since
    std::string data_;
    std::unique_ptr<Db> db_;
    std::mutex mu_;
    std::mutex log_mu_;                                     // the log file, written by any thread
};

json::Value flags_json(uint32_t flags);

// Of two files with the same content, whether a is the one to keep: the one written to the disk first (its creation
// time; a copy is created when it is copied), wherever it is. A time not known (0) counts as last; ties: the shorter
// path, then the older modification time, then the lower id.
inline bool first_copy(int64_t a_created, const std::string& a_rel, int64_t a_mtime, int64_t a_id,
                       int64_t b_created, const std::string& b_rel, int64_t b_mtime, int64_t b_id) {
    const int64_t ac = a_created > 0 ? a_created : INT64_MAX, bc = b_created > 0 ? b_created : INT64_MAX;
    if (ac != bc) return ac < bc;
    if (a_rel.size() != b_rel.size()) return a_rel.size() < b_rel.size();
    if (a_mtime != b_mtime) return a_mtime < b_mtime;
    return a_id < b_id;
}

}  // namespace kp
