// library.cpp — the catalogue's database: schema, saving scan results, queries, the trash.
#include "core/library.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <unordered_set>
#include "core/image.hpp"
#include "core/places.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;

static const char* kSchema = R"SQL(
CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY, value TEXT);
CREATE TABLE IF NOT EXISTS roots(id INTEGER PRIMARY KEY, path TEXT NOT NULL, pkey TEXT NOT NULL UNIQUE, added_ms INTEGER);
CREATE TABLE IF NOT EXISTS files(
  id INTEGER PRIMARY KEY,
  root_id INTEGER NOT NULL REFERENCES roots(id),
  path TEXT NOT NULL, pkey TEXT NOT NULL UNIQUE, rel TEXT, ext TEXT, kind TEXT,
  size INTEGER, mtime INTEGER, hash TEXT,
  width INTEGER, height INTEGER, duration REAL,
  taken INTEGER, taken_text TEXT, lat REAL, lon REAL,
  make TEXT, model TEXT, lens TEXT, software TEXT,
  phash INTEGER, dhash INTEGER, sharpness REAL, brightness REAL, dark_frac REAL, bright_frac REAL,
  flags INTEGER DEFAULT 0, category TEXT, thumb TEXT,
  group_id INTEGER, group_kind TEXT, best INTEGER DEFAULT 0, suggest INTEGER DEFAULT 0, reason TEXT,
  status TEXT DEFAULT 'ok', error TEXT, version INTEGER, seen_ms INTEGER, scanned_ms INTEGER,
  trash_path TEXT, trashed_ms INTEGER
);
CREATE INDEX IF NOT EXISTS files_root ON files(root_id);
CREATE INDEX IF NOT EXISTS files_hash ON files(hash);
CREATE INDEX IF NOT EXISTS files_taken ON files(taken);
CREATE INDEX IF NOT EXISTS files_group ON files(group_id);
CREATE INDEX IF NOT EXISTS files_status ON files(status, category);
CREATE INDEX IF NOT EXISTS files_status_taken ON files(status, taken DESC, id DESC);
CREATE TABLE IF NOT EXISTS events(id INTEGER PRIMARY KEY, start TEXT, end TEXT, count INTEGER, photos INTEGER, videos INTEGER,
  place TEXT, places TEXT, cover INTEGER);
CREATE TABLE IF NOT EXISTS faces(id INTEGER PRIMARY KEY, file_id INTEGER NOT NULL, x REAL, y REAL, w REAL, h REAL, conf REAL, emb BLOB,
  crop TEXT, person_id INTEGER, locked INTEGER DEFAULT 0);
CREATE INDEX IF NOT EXISTS faces_file ON faces(file_id);
CREATE INDEX IF NOT EXISTS faces_person ON faces(person_id);
CREATE TABLE IF NOT EXISTS persons(id INTEGER PRIMARY KEY, name TEXT, hidden INTEGER DEFAULT 0, cover INTEGER, created_ms INTEGER);
CREATE TABLE IF NOT EXISTS trash_log(id INTEGER PRIMARY KEY, file_id INTEGER, from_path TEXT, to_path TEXT, at_ms INTEGER, restored_ms INTEGER);
)SQL";

static std::string shard(const std::string& key) { return key.size() >= 2 ? key.substr(0, 2) : "00"; }

Library::~Library() = default;

Library::Library(const std::string& data) : data_(platform::absolute(data)) {
    if (!platform::make_dirs(data_)) throw DbError("cannot make the data folder " + data_);
    db_ = std::make_unique<Db>(data_ + platform::native("/library.db"));
    db_->exec(kSchema);
    // added after the first version: columns of the AI pass
    add_column("files", "faces", "INTEGER");
    add_column("files", "face_area", "REAL");
    add_column("files", "emb", "BLOB");
    add_column("files", "ai_labels", "TEXT");
    add_column("files", "ai_version", "INTEGER");
    // places and events
    add_column("files", "place", "TEXT");                 // "普莱森顿 · 美国"; '' when the GPS position is nowhere near a town
    add_column("files", "place_en", "TEXT");
    add_column("files", "country", "TEXT");               // ISO code
    add_column("files", "event_id", "INTEGER");
    add_column("files", "face_version", "INTEGER");
    add_column("files", "tiny", "BLOB");                    // tiny(): a 32-pixel picture made from the thumbnail
    db_->exec("CREATE INDEX IF NOT EXISTS files_event ON files(event_id)");
    add_column("files", "ai_error", "TEXT");                // why the AI or the face pass failed on it (errors())
    add_column("files", "created", "INTEGER");
    add_column("files", "persons", "INTEGER");               // people the person detector found (journey film); NULL: not looked               // when the file was written to the disk (keeps the first of copies)
    add_column("trash_log", "copy_of", "INTEGER");          // trash_copies(): the file kept, of which this was a copy
    add_column("trash_log", "deleted_ms", "INTEGER");       // empty_trash(): deleted for good
    if (setting("schema").empty()) set_setting("schema", "1");
}

void Library::add_column(const char* table, const char* column, const char* type) {
    auto s = db_->prepare((std::string("PRAGMA table_info(") + table + ")").c_str());
    while (s.step()) if (s.text(1) == column) return;
    db_->exec((std::string("ALTER TABLE ") + table + " ADD COLUMN " + column + " " + type).c_str());
}

std::string category_of(uint32_t f, const std::string& kind) {
    if (f & kScreenshot) return "screenshot";
    if (f & kSelfie) return "selfie";
    if (f & kPeople) return "people";
    if (f & kDocument) return "document";
    if (f & kFood) return "food";
    if (f & kPet) return "pet";
    if (f & kLandscape) return "landscape";
    if (f & kNoCamera) return "saved";
    return kind;
}

std::string Library::thumb_path(const std::string& key) const { return data_ + platform::native("/thumbs/") + shard(key) + platform::native("/") + key + ".webp"; }
std::string Library::preview_path(const std::string& key) const { return data_ + platform::native("/previews/") + shard(key) + platform::native("/") + key + ".webp"; }

std::string Library::setting(const std::string& key, const std::string& fallback) { return setting_unlocked(key, fallback); }
std::string Library::setting_unlocked(const std::string& key, const std::string& fallback) {
    auto s = db_->prepare("SELECT value FROM meta WHERE key=?");
    s.bind(1, key);
    return s.step() ? s.text(0) : fallback;
}
void Library::set_setting(const std::string& key, const std::string& value) {
    db_->prepare("INSERT INTO meta(key,value) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value").bind(1, key).bind(2, value).run();
}

int64_t Library::root_id(const std::string& root) {
    const std::string path = platform::absolute(root), k = platform::key_of(path);
    auto s = db_->prepare("SELECT id FROM roots WHERE pkey=?");
    s.bind(1, k);
    if (s.step()) return s.i64(0);
    db_->prepare("INSERT INTO roots(path,pkey,added_ms) VALUES(?,?,?)").bind(1, path).bind(2, k).bind(3, platform::now_ms()).run();
    return db_->last_id();
}
std::vector<std::pair<int64_t, std::string>> Library::roots() {
    std::vector<std::pair<int64_t, std::string>> out;
    auto s = db_->prepare("SELECT id, path FROM roots ORDER BY id");
    while (s.step()) out.push_back({s.i64(0), s.text(1)});
    return out;
}

std::unordered_map<std::string, Library::Known> Library::known(int64_t root_id) {
    std::unordered_map<std::string, Known> m;
    auto s = db_->prepare("SELECT pkey, id, size, mtime, version, status, COALESCE(created, 0) FROM files WHERE root_id=?");
    s.bind(1, root_id);
    while (s.step()) m[s.text(0)] = Known{s.i64(1), s.i64(2), s.i64(3), int(s.i64(4)), s.text(5), s.i64(6)};
    return m;
}

void Library::set_created(const std::vector<std::pair<int64_t, int64_t>>& id_created) {
    if (id_created.empty()) return;
    std::lock_guard<std::mutex> l(mu_);
    Transaction t(*db_);
    auto s = db_->prepare("UPDATE files SET created=? WHERE id=?");
    for (auto& [id, created] : id_created) {
        if (created > 0) s.bind(1, created); else s.bind_null(1);
        s.bind(2, id);
        s.run();
    }
    t.commit();
}

void Library::save(const std::vector<FileInfo>& batch) {
    if (batch.empty()) return;
    std::lock_guard<std::mutex> l(mu_);
    Transaction t(*db_);
    // the AI results of the files taken from (see below), read first
    // place: NULL is "not worked out yet", '' is "nowhere near a town": kept as it is
    struct AiCopy { std::string pkey, emb, labels, place, place_en, country; int64_t ai_version = 0, faces = 0, face_version = 0; double face_area = 0;
                    bool place_null = true; };
    std::vector<AiCopy> reused;
    {
        auto r = db_->prepare("SELECT emb, ai_labels, ai_version, faces, face_area, place, place_en, country, face_version FROM files WHERE id=? AND ai_version IS NOT NULL");
        for (auto& f : batch) {
            if (!f.reused_from || f.status != "ok") continue;
            r.bind(1, f.reused_from);
            if (r.step())
                reused.push_back(AiCopy{platform::key_of(f.path), r.blob(0), r.text(1), r.text(5), r.text(6), r.text(7), r.i64(2), r.i64(3),
                                        r.null(8) ? 0 : r.i64(8), r.f64(4), r.null(5)});
            r.reset();
        }
    }
    auto s = db_->prepare(R"SQL(
INSERT INTO files(root_id,path,pkey,rel,ext,kind,size,mtime,hash,width,height,duration,taken,taken_text,lat,lon,make,model,lens,software,
                  phash,dhash,sharpness,brightness,dark_frac,bright_frac,flags,category,thumb,status,error,version,seen_ms,scanned_ms,created)
VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)
ON CONFLICT(pkey) DO UPDATE SET root_id=excluded.root_id, path=excluded.path, rel=excluded.rel, ext=excluded.ext, kind=excluded.kind,
  size=excluded.size, mtime=excluded.mtime, hash=excluded.hash, width=excluded.width, height=excluded.height, duration=excluded.duration,
  taken=excluded.taken, taken_text=excluded.taken_text, lat=excluded.lat, lon=excluded.lon, make=excluded.make, model=excluded.model,
  lens=excluded.lens, software=excluded.software, phash=excluded.phash, dhash=excluded.dhash, sharpness=excluded.sharpness,
  brightness=excluded.brightness, dark_frac=excluded.dark_frac, bright_frac=excluded.bright_frac, flags=excluded.flags,
  category=excluded.category, thumb=excluded.thumb, status=excluded.status, error=excluded.error, version=excluded.version,
  seen_ms=excluded.seen_ms, scanned_ms=excluded.scanned_ms, created=excluded.created, trash_path=NULL, trashed_ms=NULL,
  faces=NULL, face_area=NULL, emb=NULL, ai_labels=NULL, ai_version=NULL, place=NULL, place_en=NULL, country=NULL, face_version=NULL, tiny=NULL,
  persons=NULL
)SQL");
    const int64_t now = platform::now_ms();
    for (auto& f : batch) {
        int i = 1;
        s.bind(i++, f.root_id); s.bind(i++, f.path); s.bind(i++, platform::key_of(f.path)); s.bind(i++, f.rel); s.bind(i++, f.ext); s.bind(i++, f.kind);
        s.bind(i++, int64_t(f.size)); s.bind(i++, f.mtime); s.bind(i++, f.hash); s.bind(i++, f.width); s.bind(i++, f.height); s.bind(i++, f.duration);
        s.bind(i++, f.taken); s.bind(i++, f.taken_text);
        if (f.has_gps) { s.bind(i++, f.lat); s.bind(i++, f.lon); } else { s.bind_null(i++); s.bind_null(i++); }
        s.bind(i++, f.make); s.bind(i++, f.model); s.bind(i++, f.lens); s.bind(i++, f.software);
        s.bind(i++, int64_t(f.phash)); s.bind(i++, int64_t(f.dhash)); s.bind(i++, f.sharpness); s.bind(i++, f.brightness); s.bind(i++, f.dark_frac); s.bind(i++, f.bright_frac);
        s.bind(i++, int64_t(f.flags)); s.bind(i++, f.category); s.bind(i++, f.thumb); s.bind(i++, f.status); s.bind(i++, f.error);
        s.bind(i++, kAnalysisVersion); s.bind(i++, now); s.bind(i++, now);
        if (f.created > 0) s.bind(i++, f.created); else s.bind_null(i++);
        s.run();
    }
    // the files whose content was already here: the AI's results too (picture description, labels, faces counted, place),
    // so the AI pass and the face pass have nothing to do for them. Their faces are not copied: a person's pictures stay
    // the distinct ones. Applied after the rows above, read before them (the file taken from may be the same row, which
    // the row above has just emptied of them: the same file with a new modification time).
    auto ai = db_->prepare(R"SQL(
UPDATE files SET emb=?, ai_labels=?, ai_version=?, faces=?, face_area=?, place=?, place_en=?, country=?, face_version=? WHERE pkey=?
)SQL");
    for (size_t k = 0; k < reused.size(); k++) {
        const AiCopy& a = reused[k];
        if (a.pkey.empty()) continue;
        a.emb.empty() ? ai.bind_null(1) : ai.bind_blob(1, a.emb);
        ai.bind(2, a.labels); ai.bind(3, a.ai_version); ai.bind(4, a.faces); ai.bind(5, a.face_area);
        if (a.place_null) { ai.bind_null(6); ai.bind_null(7); ai.bind_null(8); } else { ai.bind(6, a.place); ai.bind(7, a.place_en); ai.bind(8, a.country); }
        a.face_version ? ai.bind(9, a.face_version) : ai.bind_null(9);
        ai.bind(10, a.pkey);
        ai.run();
    }
    t.commit();
    emb_gen_++;
}

bool Library::reuse_analysis(FileInfo& f) {
    if (f.hash.empty()) return false;
    std::lock_guard<std::mutex> l(mu_);
    // the file kept (ok) before one in the trash; this version's analysis only
    auto s = db_->prepare(R"SQL(
SELECT id, width, height, duration, taken, taken_text, lat, lon, make, model, lens, software, phash, dhash, sharpness, brightness,
       dark_frac, bright_frac, flags, category, thumb
FROM files WHERE hash=? AND size=? AND status IN ('ok','trashed') AND version=? AND thumb<>''
ORDER BY status='ok' DESC, id LIMIT 1
)SQL");
    s.bind(1, f.hash).bind(2, int64_t(f.size)).bind(3, kAnalysisVersion);
    if (!s.step()) return false;
    const std::string thumb = s.text(20);
    if (!platform::exists(thumb_path(thumb))) return false;             // its thumbnail is gone: analysed again
    int c = 0;
    f.reused_from = s.i64(c++);
    f.width = int(s.i64(c++)); f.height = int(s.i64(c++)); f.duration = s.f64(c++);
    f.taken = s.i64(c++); f.taken_text = s.text(c++);
    f.has_gps = !s.null(c); f.lat = s.f64(c++); f.lon = s.f64(c++);
    f.make = s.text(c++); f.model = s.text(c++); f.lens = s.text(c++); f.software = s.text(c++);
    f.phash = uint64_t(s.i64(c++)); f.dhash = uint64_t(s.i64(c++));
    f.sharpness = s.f64(c++); f.brightness = s.f64(c++); f.dark_frac = s.f64(c++); f.bright_frac = s.f64(c++);
    f.flags = uint32_t(s.i64(c++)); f.category = s.text(c++);
    f.thumb = thumb;
    f.status = "ok";
    f.error.clear();
    return true;
}

std::vector<AiTodo> Library::ai_todo() {
    std::lock_guard<std::mutex> l(mu_);
    std::vector<AiTodo> out;
    auto s = db_->prepare("SELECT id, thumb, kind, flags FROM files WHERE status='ok' AND thumb<>'' AND (ai_version IS NULL OR ai_version<?) ORDER BY id");
    s.bind(1, int64_t(kAiVersion));
    while (s.step()) out.push_back(AiTodo{s.i64(0), s.text(1), s.text(2), uint32_t(s.i64(3))});
    return out;
}

void Library::save_ai(const std::vector<AiInfo>& batch) {
    if (batch.empty()) return;
    std::lock_guard<std::mutex> l(mu_);
    Transaction t(*db_);
    auto s = db_->prepare("UPDATE files SET faces=?, face_area=?, emb=?, ai_labels=?, flags=?, category=?, ai_version=?, ai_error=? WHERE id=?");
    for (auto& a : batch) {
        s.bind(1, int64_t(a.faces)); s.bind(2, a.face_area);
        if (a.embedding.empty()) s.bind_null(3); else s.bind_blob(3, a.embedding);
        s.bind(4, a.labels); s.bind(5, int64_t(a.flags)); s.bind(6, a.category); s.bind(7, int64_t(kAiVersion));
        if (a.error.empty()) s.bind_null(8); else s.bind(8, a.error);
        s.bind(9, a.id);
        s.run();
    }
    t.commit();
    emb_gen_++;
}

int64_t Library::ai_done() {
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare("SELECT COUNT(*) FROM files WHERE status='ok' AND emb IS NOT NULL");
    s.step();
    return s.i64(0);
}

Value Library::search(const std::vector<float>& q, const Value& filter, int limit) {
    std::vector<std::pair<float, int64_t>> scored;
    {
        std::lock_guard<std::mutex> l(mu_);
        auto dv = db_->prepare("PRAGMA data_version");
        const int64_t seen = dv.step() ? dv.i64(0) : 0;
        if (embs_gen_ != emb_gen_ || embs_seen_ != seen) {
            embs_.clear();
            auto s = db_->prepare("SELECT id, emb FROM files WHERE status='ok' AND emb IS NOT NULL");
            while (s.step()) {
                const std::string b = s.blob(1);
                if (b.size() != 4 + 512) continue;
                Emb e;
                e.id = s.i64(0);
                std::memcpy(&e.scale, b.data(), 4);
                e.v.assign(reinterpret_cast<const int8_t*>(b.data()) + 4, reinterpret_cast<const int8_t*>(b.data()) + 4 + 512);
                embs_.push_back(std::move(e));
            }
            embs_gen_ = emb_gen_;
            embs_seen_ = seen;
        }
        // the query in the same 8-bit form; the dot product then in integers
        float qmax = 1e-9f;
        for (float x : q) qmax = std::max(qmax, std::fabs(x));
        int8_t qi[512];
        for (int i = 0; i < 512; i++) qi[i] = int8_t(std::lround(q[size_t(i)] / qmax * 127));
        const float qscale = qmax / 127;
        scored.reserve(embs_.size());
        for (auto& e : embs_) {
            int32_t dot = 0;
            for (int i = 0; i < 512; i++) dot += int32_t(e.v[size_t(i)]) * qi[i];
            scored.push_back({float(dot) * e.scale * qscale, e.id});
        }
    }
    const size_t keep = std::min(scored.size(), size_t(std::max(limit * 4, 400)));    // room for the filter
    std::partial_sort(scored.begin(), scored.begin() + long(keep), scored.end(), [](auto& a, auto& b) { return a.first > b.first; });
    scored.resize(keep);
    Value ids = Value::array();
    for (auto& p : scored) ids.push(p.second);
    Value f = filter.is_object() ? filter : Value::object();
    f.set("ids", ids);
    f.set("limit", int64_t(5000));
    Value rows = query(f)["files"];
    std::unordered_map<int64_t, Value> by;
    for (auto& r : rows.items()) by[r["id"].integer()] = r;
    Value files = Value::array();
    // CLIP's scores sit close together (a match about 0.40 to 0.45, nothing in common about 0.3): past the first twelve,
    // what falls more than 0.05 below the best one is left out (measured: 1 to 27 pictures kept for the queries tried)
    const float floor = scored.empty() ? 0.f : scored.front().first - 0.05f;
    for (auto& p : scored) {
        if (p.first < floor && files.size() >= 12) break;
        auto it = by.find(p.second);
        if (it == by.end()) continue;
        Value r = it->second;
        r.set("score", double(p.first));
        files.push(r);
        if (int(files.size()) >= limit) break;
    }
    return Value::object({{"files", files}, {"searched", int64_t(embs_.size())}});
}

void Library::touch_seen(const std::vector<int64_t>& ids, int64_t scan_ms) {
    if (ids.empty()) return;
    std::lock_guard<std::mutex> l(mu_);
    Transaction t(*db_);
    // a file that was missing and is back is ok again (unless it is in the trash)
    auto s = db_->prepare("UPDATE files SET seen_ms=?, status=CASE WHEN status='missing' THEN 'ok' ELSE status END WHERE id=?");
    for (auto id : ids) { s.bind(1, scan_ms).bind(2, id); s.run(); }
    t.commit();
}

int Library::mark_missing(int64_t root_id, int64_t scan_ms) {
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare("UPDATE files SET status='missing' WHERE root_id=? AND status IN ('ok','error') AND (seen_ms IS NULL OR seen_ms<?)");
    s.bind(1, root_id).bind(2, scan_ms).run();
    return db_->changes();
}

int64_t Library::forget_under(const std::string& dir) {
    const std::string prefix = platform::key_of(platform::absolute(dir)) + platform::native("/");
    std::vector<std::pair<int64_t, std::string>> gone;
    std::lock_guard<std::mutex> l(mu_);
    {
        auto s = db_->prepare("SELECT id, thumb FROM files WHERE substr(pkey, 1, ?)=?");
        s.bind(1, int64_t(prefix.size())).bind(2, prefix);
        while (s.step()) gone.push_back({s.i64(0), s.text(1)});
    }
    if (gone.empty()) return 0;
    Transaction t(*db_);
    auto f = db_->prepare("DELETE FROM faces WHERE file_id=?");
    auto d = db_->prepare("DELETE FROM files WHERE id=?");
    for (auto& g : gone) { f.bind(1, g.first); f.run(); d.bind(1, g.first); d.run(); }
    t.commit();
    emb_gen_++;
    return int64_t(gone.size());
}

int64_t Library::prune_thumbs() {
    std::unordered_set<std::string> used;
    {
        std::lock_guard<std::mutex> l(mu_);
        auto s = db_->prepare("SELECT DISTINCT thumb FROM files WHERE thumb<>''");
        while (s.step()) used.insert(s.text(0));
    }
    int64_t removed = 0;
    for (const std::string& sub : {platform::native("/thumbs"), platform::native("/previews")}) {
        const std::string dir = data_ + sub;
        if (!platform::is_dir(dir)) continue;
        platform::walk(dir, {}, [&](const platform::DirEntry& e) {
            const size_t slash = e.path.find_last_of(platform::separator()), dot = e.path.find_last_of('.');
            if (dot == std::string::npos || dot < slash) return;
            if (!used.count(e.path.substr(slash + 1, dot - slash - 1)) && platform::remove_file(e.path)) removed++;
        }, [](const std::string&, const std::string&) {});
    }
    return removed;
}

json::Value flags_json(uint32_t flags) {
    Value a = Value::array();
    for (auto& f : kFlagNames) if (flags & f.bit) a.push(f.name);
    return a;
}

static const char* kColumns = "id,path,rel,kind,ext,size,width,height,duration,taken_text,lat,lon,make,model,lens,flags,category,group_id,group_kind,"
                              "best,suggest,reason,sharpness,brightness,status,error,trash_path,thumb,hash,mtime,software,faces,face_area,ai_labels,place,place_en,country,event_id";
static Value row_json(Stmt& s) {
    Value o = Value::object();
    int c = 0;
    o.set("id", s.i64(c++)); o.set("path", s.text(c++)); o.set("rel", s.text(c++)); o.set("kind", s.text(c++)); o.set("ext", s.text(c++));
    o.set("size", s.i64(c++)); o.set("width", s.i64(c++)); o.set("height", s.i64(c++));
    const double dur = s.f64(c++); if (dur > 0) o.set("duration", dur);
    o.set("taken", s.text(c++));
    if (!s.null(c)) { o.set("lat", s.f64(c)); o.set("lon", s.f64(c + 1)); }
    c += 2;
    for (const char* k : {"make", "model", "lens"}) { std::string v = s.text(c++); if (!v.empty()) o.set(k, v); }
    o.set("flags", flags_json(uint32_t(s.i64(c++))));
    o.set("category", s.text(c++));
    if (!s.null(c)) { o.set("group", s.i64(c)); o.set("group_kind", s.text(c + 1)); o.set("best", s.i64(c + 2) != 0); }
    c += 3;
    o.set("suggest_delete", s.i64(c++) != 0);
    { std::string r = s.text(c++); if (!r.empty()) o.set("reason", r); }
    o.set("sharpness", s.f64(c++)); o.set("brightness", s.f64(c++));
    o.set("status", s.text(c++));
    { std::string e = s.text(c++); if (!e.empty()) o.set("error", e); }
    { std::string t = s.text(c++); if (!t.empty()) o.set("trash_path", t); }
    o.set("thumb", s.text(c++)); o.set("hash", s.text(c++)); o.set("mtime", s.i64(c++));
    { std::string v = s.text(c++); if (!v.empty()) o.set("software", v); }
    if (!s.null(c)) { o.set("faces", s.i64(c)); o.set("face_area", s.f64(c + 1)); }
    c += 2;
    { std::string v = s.text(c++); if (!v.empty()) { try { o.set("labels", Value::parse(v)); } catch (...) {} } }
    for (const char* k : {"place", "place_en", "country"}) { std::string v = s.text(c++); if (!v.empty()) o.set(k, v); }
    if (!s.null(c)) o.set("event", s.i64(c));
    c++;
    return o;
}

std::string Library::where_of(const Value& f, std::vector<std::pair<int, std::string>>& binds) {
    std::string where = " WHERE 1=1";
    const std::string status = f["status"].str("ok");
    if (status != "all") { where += " AND status=?"; binds.push_back({0, status}); }
    if (f.has("category")) { where += " AND category=?"; binds.push_back({0, f["category"].str()}); }
    if (f.has("kind")) { where += " AND kind=?"; binds.push_back({0, f["kind"].str()}); }
    if (f.has("flag")) {
        uint32_t bit = 0;
        for (auto& n : kFlagNames) if (f["flag"].str() == n.name) bit = n.bit;
        where += " AND (flags & ?)<>0";
        binds.push_back({1, std::to_string(bit)});
    }
    if (f["grouped"].boolean()) where += " AND group_id IS NOT NULL";
    if (f.has("group")) { where += " AND group_id=?"; binds.push_back({1, std::to_string(f["group"].integer())}); }
    if (f["suggest"].boolean()) where += " AND suggest=1";
    if (f.has("q")) {
        where += " AND (path LIKE ? OR model LIKE ? OR lens LIKE ? OR place LIKE ? OR place_en LIKE ?)";
        for (int i = 0; i < 5; i++) binds.push_back({0, "%" + f["q"].str() + "%"});
    }
    if (f.has("place")) { where += " AND (place LIKE ? OR place_en LIKE ?)"; for (int i = 0; i < 2; i++) binds.push_back({0, "%" + f["place"].str() + "%"}); }
    if (f.has("country")) { where += " AND country=?"; binds.push_back({0, f["country"].str()}); }
    if (f.has("person")) { where += " AND id IN (SELECT file_id FROM faces WHERE person_id=?)"; binds.push_back({1, std::to_string(f["person"].integer())}); }
    if (f.has("event")) { where += " AND event_id=?"; binds.push_back({1, std::to_string(f["event"].integer())}); }
    if (f.has("from")) { where += " AND taken_text>=?"; binds.push_back({0, f["from"].str()}); }
    if (f.has("to")) { where += " AND taken_text<?"; binds.push_back({0, f["to"].str()}); }
    if (f.has("ids")) {
        where += " AND id IN (";
        for (size_t i = 0; i < f["ids"].size(); i++) { where += i ? ",?" : "?"; binds.push_back({1, std::to_string(f["ids"][i].integer())}); }
        where += ")";
    }
    return where;
}

static void bind_values(Stmt& s, const std::vector<std::pair<int, std::string>>& binds) {
    int i = 1;
    for (auto& b : binds) { if (b.first) s.bind(i++, int64_t(std::stoll(b.second))); else s.bind(i++, b.second); }
}

static std::string base64(const std::string& in) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    for (size_t i = 0; i < in.size(); i += 3) {
        const uint32_t n = (uint32_t(uint8_t(in[i])) << 16) | (i + 1 < in.size() ? uint32_t(uint8_t(in[i + 1])) << 8 : 0) |
                           (i + 2 < in.size() ? uint32_t(uint8_t(in[i + 2])) : 0);
        out += t[(n >> 18) & 63];
        out += t[(n >> 12) & 63];
        out += i + 1 < in.size() ? t[(n >> 6) & 63] : '=';
        out += i + 2 < in.size() ? t[n & 63] : '=';
    }
    return out;
}

Value Library::query(const Value& f) {
    std::vector<std::pair<int, std::string>> binds;          // 0: text, 1: integer (as text)
    const std::string where = where_of(f, binds);
    const std::string sort = f["sort"].str("taken");
    const std::string order = sort == "size" ? " ORDER BY size DESC" : sort == "path" ? " ORDER BY path" : sort == "oldest" ? " ORDER BY taken, id" : sort == "group" ? " ORDER BY group_id, best DESC, taken"
                                                                                                                          : " ORDER BY taken DESC, id DESC";
    const int64_t limit = std::clamp<int64_t>(f["limit"].integer(200), 1, 5000), offset = std::max<int64_t>(0, f["offset"].integer(0));
    auto bind_all = [&](Stmt& s) { bind_values(s, binds); };
    std::lock_guard<std::mutex> l(mu_);
    Value out = Value::object({{"offset", offset}});
    // count "0": the files only, not how many there are in all (a scan of everything the filter keeps)
    if (f["count"].str("1") != "0") {
        auto c = db_->prepare(("SELECT COUNT(*), COALESCE(SUM(size),0) FROM files" + where).c_str());
        bind_all(c);
        c.step();
        out.set("total", c.i64(0));
        out.set("bytes", c.i64(1));
    }
    auto s = db_->prepare((std::string("SELECT ") + kColumns + " FROM files" + where + order + " LIMIT ? OFFSET ?").c_str());
    bind_all(s);
    s.bind(int(binds.size()) + 1, limit).bind(int(binds.size()) + 2, offset);
    Value files = Value::array();
    while (s.step()) files.push(row_json(s));
    if (f["tiny"].boolean() || f["tiny"].str() == "1") {
        // only those already made (make_tinies() does the rest in the background): making 300 here held the page up
        Value with = Value::array();
        auto ts = db_->prepare("SELECT tiny FROM files WHERE id=?");
        for (auto& x : files.items()) {
            Value r = x;
            ts.bind(1, r["id"].integer());
            const std::string t = ts.step() && !ts.null(0) ? ts.blob(0) : std::string();
            ts.reset();
            if (!t.empty()) r.set("tiny", "data:image/webp;base64," + base64(t));
            with.push(r);
        }
        files = with;
    }
    out.set("files", files);
    return out;
}

Value Library::timeline(const Value& f) {
    const std::string sort = f["sort"].str("taken");
    Value months = Value::array();
    if (sort != "taken" && sort != "oldest") return Value::object({{"months", months}});
    std::vector<std::pair<int, std::string>> binds;
    const std::string where = where_of(f, binds);
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare(("SELECT substr(taken_text,1,7) AS m, COUNT(*) FROM files" + where + " GROUP BY m ORDER BY m" +
                           (sort == "oldest" ? "" : " DESC")).c_str());
    bind_values(s, binds);
    while (s.step()) months.push(Value::object({{"month", s.text(0)}, {"count", s.i64(1)}}));
    return Value::object({{"months", months}});
}

// 32 pixels on the long side, WebP at quality 40: 300 to 600 bytes
static std::string make_tiny(const std::string& thumb_path) {
    std::string bytes, err;
    if (!platform::read_file(thumb_path, bytes, err)) return "";
    Decoded d;
    if (!decode_small("webp", bytes, 32, d, err)) return "";
    return encode_webp(resize_fit(d.img, 32), 40.f);
}

std::string Library::tiny_unlocked(int64_t id, const std::string& thumb) {
    auto s = db_->prepare("SELECT tiny FROM files WHERE id=?");
    s.bind(1, id);
    if (s.step() && !s.null(0)) return s.blob(0);
    if (thumb.empty()) return "";
    const std::string t = make_tiny(thumb_path(thumb));
    if (!t.empty()) { auto u = db_->prepare("UPDATE files SET tiny=? WHERE id=?"); u.bind_blob(1, t); u.bind(2, id); u.run(); }
    return t;
}

std::string Library::tiny(int64_t id) {
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare("SELECT thumb FROM files WHERE id=?");
    s.bind(1, id);
    return s.step() ? tiny_unlocked(id, s.text(0)) : "";
}

int64_t Library::make_tinies(std::atomic<bool>* stop) {
    std::vector<std::pair<int64_t, std::string>> todo;
    {
        std::lock_guard<std::mutex> l(mu_);
        auto s = db_->prepare("SELECT id, thumb FROM files WHERE tiny IS NULL AND thumb<>'' AND status IN ('ok','trashed') ORDER BY taken DESC");
        while (s.step()) todo.push_back({s.i64(0), s.text(1)});
    }
    int64_t made = 0;
    // made without the lock (reading and encoding), written a few hundred at a time
    for (size_t from = 0; from < todo.size(); from += 200) {
        if (stop && stop->load()) break;
        std::vector<std::pair<int64_t, std::string>> batch;
        for (size_t i = from; i < todo.size() && i < from + 200; i++) {
            std::string t = make_tiny(thumb_path(todo[i].second));
            if (!t.empty()) batch.push_back({todo[i].first, std::move(t)});
        }
        std::lock_guard<std::mutex> l(mu_);
        Transaction tr(*db_);
        auto u = db_->prepare("UPDATE files SET tiny=? WHERE id=? AND tiny IS NULL");
        for (auto& [id, t] : batch) { u.bind_blob(1, t); u.bind(2, id); u.run(); }
        tr.commit();
        made += int64_t(batch.size());
    }
    return made;
}

Value Library::file(int64_t id) {
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare((std::string("SELECT ") + kColumns + " FROM files WHERE id=?").c_str());
    s.bind(1, id);
    if (!s.step()) return Value();
    Value o = row_json(s);
    {
        auto fc = db_->prepare("SELECT f.id, f.person_id, p.name, f.x, f.y, f.w, f.h FROM faces f LEFT JOIN persons p ON p.id=f.person_id "
                               "WHERE f.file_id=? ORDER BY f.x");
        fc.bind(1, id);
        Value list = Value::array();
        while (fc.step()) {
            Value box = Value::array();
            for (int k = 3; k <= 6; k++) box.push(std::round(fc.f64(k) * 1000) / 1000);
            Value x = Value::object({{"face", fc.i64(0)}, {"box", box}});
            if (!fc.null(1) && fc.i64(1) > 0) x.set("person", fc.i64(1));
            if (!fc.null(2)) x.set("name", fc.text(2));
            list.push(x);
        }
        if (list.size()) o.set("face_list", list);
    }
    if (o.has("group")) {
        auto g = db_->prepare("SELECT id FROM files WHERE group_id=? AND status='ok' ORDER BY best DESC, taken");
        g.bind(1, o["group"].integer());
        Value m = Value::array();
        while (g.step()) m.push(g.i64(0));
        o.set("group_files", m);
    }
    return o;
}

Value Library::groups(const std::string& kind, int limit, int offset) {
    std::lock_guard<std::mutex> l(mu_);
    std::string where = " WHERE group_id IS NOT NULL AND status='ok'" + std::string(kind.empty() ? "" : " AND group_kind=?");
    auto c = db_->prepare(("SELECT COUNT(DISTINCT group_id), COALESCE(SUM(CASE WHEN suggest=1 THEN size ELSE 0 END),0) FROM files" + where).c_str());
    if (!kind.empty()) c.bind(1, kind);
    c.step();
    Value out = Value::object({{"groups", c.i64(0)}, {"bytes_to_free", c.i64(1)}});
    auto s = db_->prepare(("SELECT group_id, MAX(group_kind), COUNT(*), MIN(taken) FROM files" + where +
                           " GROUP BY group_id ORDER BY MIN(taken) DESC LIMIT ? OFFSET ?").c_str());
    int i = 1;
    if (!kind.empty()) s.bind(i++, kind);
    s.bind(i++, int64_t(limit)); s.bind(i++, int64_t(offset));
    Value list = Value::array();
    auto m = db_->prepare("SELECT id, best FROM files WHERE group_id=? AND status='ok' ORDER BY best DESC, taken, id");
    while (s.step()) {
        Value g = Value::object({{"group", s.i64(0)}, {"kind", s.text(1)}, {"count", s.i64(2)}});
        Value ids = Value::array();
        m.bind(1, s.i64(0));
        while (m.step()) { ids.push(m.i64(0)); if (m.i64(1)) g.set("best", m.i64(0)); }
        m.reset();
        g.set("files", ids);
        list.push(g);
    }
    out.set("list", list);
    return out;
}

Value Library::stats() {
    // one pass over the table, summed here: a dozen COUNT queries took 2.4 s on 100 000 files
    std::lock_guard<std::mutex> l(mu_);
    struct CB { int64_t count = 0, bytes = 0; void add(int64_t s) { count++; bytes += s; } Value json() const { return Value::object({{"count", count}, {"bytes", bytes}}); } };
    CB all, photos, videos, suggest, grouped, errors, missing, trashed;
    std::map<std::string, int64_t> cats, months;
    std::set<std::string> places;
    std::map<std::string, std::set<int64_t>> groups;
    int64_t flag_counts[32] = {0};
    auto s = db_->prepare("SELECT status, kind, category, flags, suggest, group_id, group_kind, size, substr(taken_text,1,7), place FROM files");
    while (s.step()) {
        const std::string st = s.text(0);
        const int64_t size = s.i64(7);
        if (st == "error") { errors.add(size); continue; }
        if (st == "missing") { missing.add(size); continue; }
        if (st == "trashed") { trashed.add(size); continue; }
        if (st != "ok") continue;
        all.add(size);
        (s.text(1) == "video" ? videos : photos).add(size);
        cats[s.text(2)]++;
        const uint32_t fl = uint32_t(s.i64(3));
        for (int b = 0; b < 32; b++) if (fl & (1u << b)) flag_counts[b]++;
        if (s.i64(4)) suggest.add(size);
        if (!s.null(5)) { grouped.add(size); groups[s.text(6)].insert(s.i64(5)); }
        const std::string m = s.text(8);
        if (!m.empty()) months[m]++;
        if (!s.null(9)) { std::string p = s.text(9); if (!p.empty()) places.insert(std::move(p)); }
    }
    Value o = Value::object();
    o.set("all", all.json()); o.set("photos", photos.json()); o.set("videos", videos.json()); o.set("suggest_delete", suggest.json());
    o.set("in_groups", grouped.json()); o.set("errors", errors.json()); o.set("missing", missing.json()); o.set("trashed", trashed.json());
    Value cat = Value::object();
    for (auto& c : cats) cat.set(c.first, c.second);
    o.set("categories", cat);
    Value fl = Value::object();
    for (auto& f : kFlagNames) for (int b = 0; b < 32; b++) if (f.bit == (1u << b) && flag_counts[b]) fl.set(f.name, flag_counts[b]);
    o.set("flags", fl);
    Value gr = Value::object();
    for (auto& g : groups) gr.set(g.first, int64_t(g.second.size()));
    o.set("groups", gr);
    Value ms = Value::array();
    for (auto it = months.rbegin(); it != months.rend(); ++it) ms.push(Value::object({{"month", it->first}, {"count", it->second}}));
    o.set("months", ms);
    {
        auto e = db_->prepare("SELECT COUNT(*) FROM events WHERE count>=3");
        e.step();
        o.set("events", e.i64(0));
        o.set("places", int64_t(places.size()));
        auto p = db_->prepare("SELECT COUNT(*) FROM (SELECT f.person_id FROM faces f JOIN files x ON x.id=f.file_id AND x.status='ok' "
                              "JOIN persons p ON p.id=f.person_id AND p.hidden=0 GROUP BY f.person_id HAVING COUNT(DISTINCT f.file_id)>=2)");
        p.step();
        o.set("persons", p.i64(0));
    }
    o.set("trash_dir", setting_unlocked("trash_dir"));
    Value rs = Value::array();
    auto r = db_->prepare("SELECT path FROM roots ORDER BY id");
    while (r.step()) rs.push(r.text(0));
    o.set("roots", rs);
    return o;
}

// trash_dir/<root folder name>/<path below the root>; " (2)", " (3)" ... before the extension when that is taken
static std::string trash_target(const std::string& trash_dir, const std::string& root, const std::string& rel) {
    std::string name = root.substr(root.find_last_of("\\/") + 1);
    if (name.empty() || name.back() == ':') name = std::string(1, root[0]) + "-drive";
    std::string base = trash_dir + platform::native("/") + name + platform::native("/") + rel;
    if (!platform::exists(base)) return base;
    const size_t dot = base.find_last_of('.'), slash = base.find_last_of("\\/");
    const std::string stem = dot != std::string::npos && dot > slash ? base.substr(0, dot) : base, ext = stem.size() < base.size() ? base.substr(stem.size()) : "";
    for (int n = 2;; n++) { std::string t = stem + " (" + std::to_string(n) + ")" + ext; if (!platform::exists(t)) return t; }
}

Value Library::trash(const std::vector<int64_t>& ids, bool dry_run, bool regroup_after) {
    const std::string dir = setting("trash_dir");
    if (dir.empty()) throw std::runtime_error("no trash folder is set: run `kairophoto config trash <folder>` first");
    Value out = Value::array();
    for (auto id : ids) {
        std::string path, rel, root, status;
        {
            std::lock_guard<std::mutex> l(mu_);
            auto s = db_->prepare("SELECT f.path, f.rel, r.path, f.status FROM files f JOIN roots r ON r.id=f.root_id WHERE f.id=?");
            s.bind(1, id);
            if (!s.step()) { out.push(Value::object({{"id", id}, {"ok", false}, {"error", "no such file in the catalogue"}})); continue; }
            path = s.text(0); rel = s.text(1); root = s.text(2); status = s.text(3);
        }
        if (status == "trashed") { out.push(Value::object({{"id", id}, {"ok", false}, {"error", "already in the trash"}})); continue; }
        const std::string to = trash_target(dir, root, rel);
        Value r = Value::object({{"id", id}, {"path", path}, {"to", to}});
        if (dry_run) { r.set("ok", true); out.push(r); continue; }
        std::string err;
        if (!platform::move_file(path, to, err)) { r.set("ok", false); r.set("error", err); out.push(r); log("trash", path, err); continue; }
        {
            std::lock_guard<std::mutex> l(mu_);
            const int64_t now = platform::now_ms();
            db_->prepare("UPDATE files SET status='trashed', trash_path=?, trashed_ms=? WHERE id=?").bind(1, to).bind(2, now).bind(3, id).run();
            db_->prepare("INSERT INTO trash_log(file_id,from_path,to_path,at_ms) VALUES(?,?,?,?)").bind(1, id).bind(2, path).bind(3, to).bind(4, now).run();
        }
        r.set("ok", true);
        out.push(r);
    }
    if (!dry_run && regroup_after) regroup();
    return out;
}

Value Library::restore(const std::vector<int64_t>& ids, bool dry_run) {
    Value out = Value::array();
    for (auto id : ids) {
        std::string path, from;
        {
            std::lock_guard<std::mutex> l(mu_);
            auto s = db_->prepare("SELECT path, trash_path FROM files WHERE id=? AND status='trashed'");
            s.bind(1, id);
            if (!s.step()) { out.push(Value::object({{"id", id}, {"ok", false}, {"error", "not in the trash"}})); continue; }
            path = s.text(0); from = s.text(1);
        }
        Value r = Value::object({{"id", id}, {"path", path}, {"from", from}});
        if (dry_run) { r.set("ok", !platform::exists(path)); if (platform::exists(path)) r.set("error", "a file is at its place again"); out.push(r); continue; }
        std::string err;
        if (!platform::move_file(from, path, err)) { r.set("ok", false); r.set("error", err); out.push(r); log("restore", from, err); continue; }
        {
            std::lock_guard<std::mutex> l(mu_);
            db_->prepare("UPDATE files SET status='ok', trash_path=NULL, trashed_ms=NULL WHERE id=?").bind(1, id).run();
            db_->prepare("UPDATE trash_log SET restored_ms=? WHERE file_id=? AND restored_ms IS NULL").bind(1, platform::now_ms()).bind(2, id).run();
        }
        r.set("ok", true);
        out.push(r);
    }
    if (!dry_run) regroup();
    return out;
}

}  // namespace kp
