// cleanup.cpp — Library::trash_copies (every extra exact copy to the trash, each one checked first) and
// Library::empty_trash (deleting for good what is in the trash; by default only copies of a file still kept).
// Nothing is moved or deleted on the catalogue's word alone: each file is checked on disk, then and there, against the
// copy that stays, and anything in doubt is left where it is.
#include <map>
#include "core/library.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;

namespace {
constexpr size_t kMaxSkipped = 200;          // the first ones are enough to say what went wrong
bool inside(const std::string& path, const std::string& dir) {
    const std::string k = platform::key_of(platform::absolute(path)), d = platform::key_of(platform::absolute(dir)) + platform::separator();
    return k.compare(0, d.size(), d) == 0;
}
// "" when `copy` is a second copy of `kept` that can go: both there, two files on disk, the same bytes; else why not
std::string redundant(const std::string& copy, const std::string& kept, const std::string& trash_dir) {
    if (!platform::exists(kept)) return "the copy to keep is not there: " + kept;
    if (inside(kept, trash_dir)) return "the copy to keep is in the trash folder: " + kept;
    if (!platform::exists(copy)) return "not there any more";
    const int same = platform::same_file(copy, kept);
    if (same == 1) return "the same file on disk as the one to keep (another path to it), not a second copy";
    if (same < 0) return "cannot tell whether it is the same file on disk as the one to keep";
    std::string err;
    const int bytes = platform::same_bytes(copy, kept, err);
    if (bytes == 0) return "its bytes differ from the one to keep: not an exact copy";
    if (bytes < 0) return "could not be compared: " + err;
    return "";
}
}  // namespace

Value Library::trash_copies(bool dry_run, int64_t after, int64_t budget_ms, bool regroup_after) {
    const std::string dir = setting("trash_dir");
    if (dir.empty()) throw std::runtime_error("no trash folder is set: run `kairophoto config trash <folder>` first");
    // Files of the same content (hash and size), wherever they are, whatever folder or account they are in: also the
    // exact copies inside a group of near duplicates (a picture, its copy and a re-saved version). Kept of each: the
    // one written to the disk first (first_copy()); the others are its copies. Sets ordered by their first id.
    struct Member { int64_t id, size, mtime, created; std::string path, rel; bool best; };
    auto choose = [](std::vector<Member>& m) {
        size_t keep = 0;
        for (size_t i = 1; i < m.size(); i++) {
            const Member& a = m[i];
            const Member& b = m[keep];
            if (first_copy(a.created, a.rel, a.mtime, a.id, b.created, b.rel, b.mtime, b.id)) keep = i;
        }
        for (size_t i = 0; i < m.size(); i++) m[i].best = i == keep;
    };
    std::map<int64_t, std::vector<Member>> groups;
    {
        std::map<std::pair<std::string, int64_t>, std::vector<Member>> same;
        std::lock_guard<std::mutex> l(mu_);
        auto s = db_->prepare("SELECT hash, id, size, mtime, path, rel, COALESCE(created, 0) FROM files WHERE status='ok' AND hash IN "
                              "(SELECT hash FROM files WHERE status='ok' AND hash<>'' GROUP BY hash HAVING COUNT(*)>1) ORDER BY id");
        while (s.step()) same[{s.text(0), s.i64(2)}].push_back(Member{s.i64(1), s.i64(2), s.i64(3), s.i64(6), s.text(4), s.text(5), false});
        for (auto& [k, m] : same) {
            if (m.size() < 2 || m.front().id <= after) continue;
            choose(m);
            groups[m.front().id] = std::move(m);
        }
    }
    int64_t files = 0, bytes = 0;
    for (auto& [g, m] : groups)
        for (auto& x : m) if (!x.best) { files++; bytes += x.size; }
    Value out = Value::object({{"groups", int64_t(groups.size())}, {"files", files}, {"bytes", bytes}, {"dry_run", dry_run}});
    if (dry_run) { out.set("next", int64_t(0)); return out; }

    const int64_t start = platform::now_ms();
    int64_t checked = 0, moved = 0, moved_bytes = 0, next = 0;
    Value skipped = Value::array();
    auto skip = [&](const Member& x, const std::string& why) {
        if (skipped.size() < kMaxSkipped) skipped.push(Value::object({{"id", x.id}, {"path", x.path}, {"error", why}}));
        log("copies", x.path, why);
    };
    for (auto it = groups.begin(); it != groups.end(); ++it) {
        auto& m = it->second;
        // the creation times as the disk has them now (the catalogue's are from the last scan)
        for (auto& x : m) if (const int64_t c = platform::created_ms(x.path); c > 0) x.created = c;
        choose(m);
        const Member* keep = nullptr;
        int bests = 0;
        for (auto& x : m) if (x.best) { keep = &x; bests++; }
        if (bests != 1) {
            for (auto& x : m) if (!x.best) skip(x, "its group has no single file to keep");
        } else {
            std::vector<int64_t> go;
            std::map<int64_t, int64_t> size_of;
            for (auto& x : m) {
                if (x.best) continue;
                checked++;
                const std::string why = redundant(x.path, keep->path, dir);
                if (!why.empty()) { skip(x, why); continue; }
                go.push_back(x.id);
                size_of[x.id] = x.size;
            }
            if (!go.empty()) {
                const Value r = trash(go, false, false);
                std::lock_guard<std::mutex> l(mu_);
                auto log = db_->prepare("UPDATE trash_log SET copy_of=? WHERE file_id=? AND restored_ms IS NULL");
                for (auto& x : r.items()) {
                    const int64_t id = x["id"].integer();
                    if (!x["ok"].boolean()) {
                        if (skipped.size() < kMaxSkipped) skipped.push(Value::object({{"id", id}, {"path", x["path"].str()}, {"error", x["error"].str()}}));
                        continue;
                    }
                    moved++;
                    moved_bytes += size_of[id];
                    log.bind(1, keep->id).bind(2, id);
                    log.run();
                }
            }
        }
        if (std::next(it) != groups.end() && platform::now_ms() - start > budget_ms) { next = it->first; break; }
    }
    if (moved && regroup_after) regroup();
    out.set("checked", checked); out.set("moved", moved); out.set("moved_bytes", moved_bytes);
    out.set("skipped", skipped); out.set("next", next);
    return out;
}

Value Library::empty_trash(bool all, bool dry_run, int64_t after, int64_t budget_ms) {
    const std::string dir = setting("trash_dir");
    if (dir.empty()) throw std::runtime_error("no trash folder is set");
    // a trash folder that cannot be seen (a drive not plugged in) is not an empty one: nothing is done
    if (!platform::is_dir(dir)) throw std::runtime_error("the trash folder cannot be reached: " + dir);
    struct Row { int64_t id, size; std::string path, at, hash; bool twin; };
    std::vector<Row> rows;
    int64_t bytes = 0, copies = 0, copies_bytes = 0;
    {
        std::lock_guard<std::mutex> l(mu_);
        auto s = db_->prepare("SELECT f.id, f.size, f.path, f.trash_path, f.hash, EXISTS(SELECT 1 FROM files o WHERE o.status='ok' AND o.hash=f.hash "
                              "AND o.size=f.size AND o.id<>f.id) FROM files f WHERE f.status='trashed' AND f.id>? ORDER BY f.id");
        s.bind(1, after);
        while (s.step()) {
            Row r{s.i64(0), s.i64(1), s.text(2), s.text(3), s.text(4), s.i64(5) != 0 && !s.text(4).empty()};
            bytes += r.size;
            if (r.twin) { copies++; copies_bytes += r.size; }
            rows.push_back(std::move(r));
        }
    }
    Value out = Value::object({{"files", int64_t(rows.size())}, {"bytes", bytes}, {"copies", copies}, {"copies_bytes", copies_bytes},
                               {"all", all}, {"dry_run", dry_run}});
    if (dry_run) { out.set("next", int64_t(0)); return out; }

    const int64_t start = platform::now_ms();
    int64_t checked = 0, deleted = 0, deleted_bytes = 0, not_copies = 0, next = 0;
    Value skipped = Value::array();
    auto skip = [&](const Row& r, const std::string& why) {
        if (skipped.size() < kMaxSkipped) skipped.push(Value::object({{"id", r.id}, {"path", r.at}, {"error", why}}));
        log("empty-trash", r.at, why);
    };
    for (size_t i = 0; i < rows.size(); i++) {
        const Row& r = rows[i];
        if (!all && !r.twin) { not_copies++; continue; }
        checked++;
        if (r.at.empty() || !inside(r.at, dir)) skip(r, "not inside the trash folder: left alone");
        else if (!platform::exists(r.at)) skip(r, "not in the trash folder any more");
        else {
            bool go = all;
            int64_t twin_id = 0;
            if (!all) {
                // the twins as the catalogue knows them, each checked on disk until one holds
                std::vector<std::pair<int64_t, std::string>> twins;
                {
                    std::lock_guard<std::mutex> l(mu_);
                    auto s = db_->prepare("SELECT id, path FROM files WHERE status='ok' AND hash=? AND size=? AND id<>? ORDER BY best DESC, id");
                    s.bind(1, r.hash).bind(2, r.size).bind(3, r.id);
                    while (s.step()) twins.push_back({s.i64(0), s.text(1)});
                }
                std::string why = "no identical file is kept outside the trash";
                for (auto& [tid, tpath] : twins) {
                    const std::string w = redundant(r.at, tpath, dir);
                    if (w.empty()) { go = true; twin_id = tid; break; }
                    why = w;
                }
                if (!go) { not_copies++; skip(r, why); }
            }
            if (go) {
                if (!platform::remove_file(r.at) || platform::exists(r.at)) skip(r, "could not be deleted (read-only or in use?)");
                else {
                    deleted++;
                    deleted_bytes += r.size;
                    std::lock_guard<std::mutex> l(mu_);
                    Transaction t(*db_);
                    db_->prepare("UPDATE trash_log SET deleted_ms=?, copy_of=COALESCE(copy_of, NULLIF(?, 0)) WHERE file_id=? AND restored_ms IS NULL AND deleted_ms IS NULL")
                        .bind(1, platform::now_ms()).bind(2, twin_id).bind(3, r.id).run();
                    db_->prepare("DELETE FROM faces WHERE file_id=?").bind(1, r.id).run();
                    db_->prepare("DELETE FROM files WHERE id=?").bind(1, r.id).run();
                    t.commit();
                }
            }
        }
        if (i + 1 < rows.size() && platform::now_ms() - start > budget_ms) { next = r.id; break; }
    }
    if (deleted) {
        std::lock_guard<std::mutex> l(mu_);
        emb_gen_++;
        // persons whose cover was among the deleted faces: another of their faces
        db_->exec("UPDATE persons SET cover=(SELECT f.id FROM faces f WHERE f.person_id=persons.id ORDER BY f.conf * MIN(f.w * f.h, 0.05) DESC LIMIT 1) "
                  "WHERE cover NOT IN (SELECT id FROM faces WHERE person_id=persons.id)");
    }
    if (next == 0 && deleted) {
        out.set("empty_folders_removed", int64_t(platform::remove_empty_dirs(dir)));
        out.set("thumbs_removed", prune_thumbs());
    }
    out.set("checked", checked); out.set("deleted", deleted); out.set("deleted_bytes", deleted_bytes); out.set("not_copies", not_copies);
    out.set("skipped", skipped); out.set("next", next);
    return out;
}

}  // namespace kp
