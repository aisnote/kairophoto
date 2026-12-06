// faces.cpp — the faces in the catalogue and the people they belong to: saving the faces the AI pass found, sorting them
// into persons (each face to the person it looks most like, or a new one), and what the user says about persons.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include "core/library.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;

std::string pack(const std::vector<float>& v) {
    float m = 1e-9f;
    for (float x : v) m = std::max(m, std::fabs(x));
    const float scale = m / 127;
    std::string s(4 + v.size(), char(0));
    std::memcpy(s.data(), &scale, 4);
    for (size_t i = 0; i < v.size(); i++) s[4 + i] = char(int8_t(std::lround(v[i] / scale)));
    return s;
}
std::vector<float> unpack(const std::string& p) {
    if (p.size() < 4) return {};
    float scale;
    std::memcpy(&scale, p.data(), 4);
    std::vector<float> v(p.size() - 4);
    for (size_t i = 0; i < v.size(); i++) v[i] = float(int8_t(p[4 + i])) * scale;
    return v;
}

std::string Library::face_path(const std::string& key) const {
    return data_ + platform::native("/faces/") + (key.size() >= 2 ? key.substr(0, 2) : "00") + platform::native("/") + key + ".webp";
}

std::vector<FaceTodo> Library::face_todo() {
    std::lock_guard<std::mutex> l(mu_);
    // faces of files analysed again are found again
    db_->exec("DELETE FROM faces WHERE file_id IN (SELECT id FROM files WHERE face_version IS NULL)");
    // and those of pictures that are no longer of people (a drawing, after a better look): found again if they are again
    auto gone = db_->prepare("UPDATE files SET face_version=NULL WHERE face_version IS NOT NULL AND ai_version IS NOT NULL AND (flags & ?)=0");
    gone.bind(1, int64_t(kPeople)).run();
    db_->exec("DELETE FROM faces WHERE file_id IN (SELECT id FROM files WHERE face_version IS NULL)");
    std::vector<FaceTodo> out;
    // photos with a face found on their thumbnail; videos whose poster shows people (their faces are looked for in
    // frames of their own)
    auto s = db_->prepare("SELECT id, path, ext, thumb, kind, COALESCE(duration, 0) FROM files WHERE status='ok' AND (kind='photo' AND faces>0 OR kind='video') "
                          "AND (flags & ?)<>0 AND ai_version=? AND (face_version IS NULL OR face_version<?) ORDER BY id");
    s.bind(1, int64_t(kPeople)); s.bind(2, int64_t(kAiVersion)); s.bind(3, int64_t(kFaceVersion));
    while (s.step()) out.push_back(FaceTodo{s.i64(0), s.text(1), s.text(2), s.text(3), s.text(4), s.f64(5)});
    return out;
}

void Library::save_faces(const std::vector<FaceSave>& batch) {
    if (batch.empty()) return;
    std::lock_guard<std::mutex> l(mu_);
    Transaction t(*db_);
    auto del = db_->prepare("DELETE FROM faces WHERE file_id=?");
    auto ins = db_->prepare("INSERT INTO faces(file_id,x,y,w,h,conf,emb,crop) VALUES(?,?,?,?,?,?,?,?)");
    auto done = db_->prepare("UPDATE files SET face_version=? WHERE id=?");
    // the reason faces could not be looked for, kept with the AI's (errors()): "faces: ..."; a later success clears it
    auto fail = db_->prepare("UPDATE files SET ai_error=? WHERE id=?");
    auto ok = db_->prepare("UPDATE files SET ai_error=NULL WHERE id=? AND ai_error LIKE 'faces: %'");
    for (auto& f : batch) {
        del.bind(1, f.file_id); del.run();
        for (auto& r : f.faces) {
            ins.bind(1, f.file_id); ins.bind(2, double(r.x)); ins.bind(3, double(r.y)); ins.bind(4, double(r.w)); ins.bind(5, double(r.h));
            ins.bind(6, double(r.conf)); ins.bind_blob(7, r.emb); ins.bind(8, r.crop);
            ins.run();
        }
        done.bind(1, int64_t(kFaceVersion)); done.bind(2, f.file_id); done.run();
        if (!f.error.empty()) { fail.bind(1, "faces: " + f.error); fail.bind(2, f.file_id); fail.run(); }
        else { ok.bind(1, f.file_id); ok.run(); }
    }
    t.commit();
}

namespace {
constexpr int kDim = 256;
// two persons whose mean faces are this close are one
constexpr float kMergePersons = 0.60f;

float dot(const float* a, const float* b) {
    float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for (int i = 0; i < kDim; i += 4) { s0 += a[i] * b[i]; s1 += a[i + 1] * b[i + 1]; s2 += a[i + 2] * b[i + 2]; s3 += a[i + 3] * b[i + 3]; }
    return (s0 + s1) + (s2 + s3);
}
struct Person {
    std::vector<float> sum;                  // of its faces' descriptions
    std::vector<float> mean;                 // sum, normalised
    int faces = 0;
    bool named = false, fresh = false;
    void normalise() {
        double n = 0;
        for (float v : sum) n += double(v) * v;
        n = std::sqrt(std::max(n, 1e-12));
        mean.resize(kDim);
        for (int i = 0; i < kDim; i++) mean[size_t(i)] = float(sum[size_t(i)] / n);
    }
};
}  // namespace

static int count_persons(Db& db) {
    auto c = db.prepare("SELECT COUNT(*) FROM (SELECT person_id FROM faces f JOIN files x ON x.id=f.file_id AND x.status='ok' WHERE person_id>0 "
                        "GROUP BY person_id HAVING COUNT(DISTINCT file_id)>=2)");
    return c.step() ? int(c.i64(0)) : 0;
}

int Library::cluster_faces() {
    std::lock_guard<std::mutex> l(mu_);
    // nothing to do: no face without a person, no face of a person that is gone, every person's cover one of its faces
    {
        auto q = db_->prepare("SELECT EXISTS(SELECT 1 FROM faces WHERE person_id IS NULL AND locked=0) "
                              "OR EXISTS(SELECT 1 FROM faces f WHERE f.person_id>0 AND NOT EXISTS (SELECT 1 FROM persons p WHERE p.id=f.person_id)) "
                              "OR EXISTS(SELECT 1 FROM persons p WHERE NOT EXISTS (SELECT 1 FROM faces f WHERE f.id=p.cover AND f.person_id=p.id) "
                              "AND EXISTS (SELECT 1 FROM faces f WHERE f.person_id=p.id))");
        if (q.step() && !q.i64(0)) return count_persons(*db_);
    }
    struct F { int64_t id, person; bool locked; std::vector<float> v; };
    std::vector<F> faces;
    {
        auto s = db_->prepare("SELECT f.id, f.person_id, f.locked, f.emb FROM faces f JOIN files x ON x.id=f.file_id WHERE x.status='ok' ORDER BY f.id");
        while (s.step()) {
            F f{s.i64(0), s.null(1) ? 0 : s.i64(1), s.i64(2) != 0, unpack(s.blob(3))};
            if (f.v.size() == size_t(kDim)) faces.push_back(std::move(f));
        }
    }
    // the persons as they are, from their faces
    std::unordered_map<int64_t, Person> persons;
    {
        auto s = db_->prepare("SELECT id, name FROM persons");
        while (s.step()) { Person& p = persons[s.i64(0)]; p.sum.assign(kDim, 0.f); p.named = !s.null(1) && !s.text(1).empty(); }
    }
    for (auto& f : faces) {
        if (f.person <= 0) continue;
        auto it = persons.find(f.person);
        if (it == persons.end()) { f.person = 0; continue; }       // a person that is gone
        for (int i = 0; i < kDim; i++) it->second.sum[size_t(i)] += f.v[size_t(i)];
        it->second.faces++;
    }
    for (auto& [id, p] : persons) p.normalise();
    // 1. each new face to the person it looks most like. The persons are compared in parallel, a block of faces at a time;
    // persons begun within the block are compared one by one after.
    std::vector<size_t> todo;
    for (size_t i = 0; i < faces.size(); i++) if (faces[i].person == 0 && !faces[i].locked) todo.push_back(i);
    std::unordered_set<int64_t> touched;                             // persons given faces now: the only ones to compare in 2.
    std::vector<int64_t> ids;
    std::vector<float> means;                                        // ids.size() x kDim
    auto snapshot = [&] {
        ids.clear(); means.clear();
        for (auto& [id, p] : persons) if (p.faces > 0) { ids.push_back(id); means.insert(means.end(), p.mean.begin(), p.mean.end()); }
    };
    auto insert_person = [&]() {
        db_->prepare("INSERT INTO persons(created_ms) VALUES(?)").bind(1, platform::now_ms()).run();
        return db_->last_id();
    };
    const int threads = int(std::max(1u, std::min(16u, std::thread::hardware_concurrency())));
    const size_t kBlock = 1024;
    Transaction t(*db_);
    for (size_t from = 0; from < todo.size(); from += kBlock) {
        const size_t to = std::min(todo.size(), from + kBlock);
        snapshot();
        std::vector<std::pair<float, int64_t>> best(to - from, {-2.f, 0});
        std::vector<std::thread> pool;
        for (int w = 0; w < threads; w++)
            pool.emplace_back([&, w] {
                for (size_t k = from + size_t(w); k < to; k += size_t(threads)) {
                    const float* v = faces[todo[k]].v.data();
                    auto& b = best[k - from];
                    for (size_t p = 0; p < ids.size(); p++) {
                        const float d = dot(v, &means[p * kDim]);
                        if (d > b.first) b = {d, ids[p]};
                    }
                }
            });
        for (auto& th : pool) th.join();
        std::vector<int64_t> begun;                                  // persons begun in this block
        for (size_t k = from; k < to; k++) {
            F& f = faces[todo[k]];
            auto b = best[k - from];
            for (int64_t id : begun) {
                const float d = dot(f.v.data(), persons[id].mean.data());
                if (d > b.first) b = {d, id};
            }
            int64_t id = b.first >= kSamePerson ? b.second : 0;
            if (!id) { id = insert_person(); persons[id].sum.assign(kDim, 0.f); persons[id].fresh = true; begun.push_back(id); }
            Person& p = persons[id];
            for (int i = 0; i < kDim; i++) p.sum[size_t(i)] += f.v[size_t(i)];
            p.faces++;
            p.normalise();
            f.person = id;
            touched.insert(id);
        }
    }
    // 2. persons that look alike become one: the smaller goes into the larger (never one named person into another)
    std::vector<int64_t> big;
    for (auto& [id, p] : persons) if (p.faces >= 2) big.push_back(id);
    std::sort(big.begin(), big.end(), [&](int64_t a, int64_t b) { return persons[a].faces != persons[b].faces ? persons[a].faces > persons[b].faces : a < b; });
    std::unordered_map<int64_t, int64_t> into;
    for (size_t i = 0; i < big.size(); i++) {
        if (into.count(big[i])) continue;
        for (size_t j = i + 1; j < big.size(); j++) {
            if (into.count(big[j])) continue;
            if (!touched.count(big[i]) && !touched.count(big[j])) continue;   // compared before, unchanged since
            Person &a = persons[big[i]], &b = persons[big[j]];
            if (a.named && b.named) continue;
            if (dot(a.mean.data(), b.mean.data()) < kMergePersons) continue;
            // a named person keeps its id
            const int64_t keep = b.named ? big[j] : big[i], gone = keep == big[i] ? big[j] : big[i];
            into[gone] = keep;
            Person &k = persons[keep], &g = persons[gone];
            for (int d = 0; d < kDim; d++) k.sum[size_t(d)] += g.sum[size_t(d)];
            k.faces += g.faces;
            k.normalise();
            g.faces = 0;
            touched.insert(keep);
            if (keep != big[i]) break;                               // big[i] itself went away
        }
    }
    // 3. written back: the faces that changed person, each person's cover (its most confident large face), the persons
    // left without faces (unnamed ones) removed
    auto set = db_->prepare("UPDATE faces SET person_id=? WHERE id=?");
    if (!todo.empty() || !into.empty()) {
        auto cur = db_->prepare("SELECT id, person_id FROM faces WHERE locked=0");
        std::unordered_map<int64_t, int64_t> now;
        while (cur.step()) now[cur.i64(0)] = cur.null(1) ? 0 : cur.i64(1);
        for (auto& f : faces) {
            if (f.locked) continue;
            int64_t p = f.person;
            while (into.count(p)) p = into[p];
            f.person = p;
            if (now[f.id] != p) { set.bind(1, p); set.bind(2, f.id); set.run(); }
        }
    }
    db_->exec("UPDATE persons SET cover=(SELECT f.id FROM faces f LEFT JOIN files x ON x.id=f.file_id WHERE f.person_id=persons.id "
              "ORDER BY x.status='ok' DESC, f.conf * MIN(f.w * f.h, 0.05) DESC LIMIT 1)");
    db_->exec("DELETE FROM persons WHERE (name IS NULL OR name='') AND NOT EXISTS (SELECT 1 FROM faces f WHERE f.person_id=persons.id)");
    t.commit();
    return count_persons(*db_);
}

Value Library::persons(int min_files, bool with_hidden) {
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare("SELECT p.id, p.name, p.hidden, p.cover, COUNT(DISTINCT f.file_id) AS n, COUNT(*) FROM persons p "
                          "JOIN faces f ON f.person_id=p.id JOIN files x ON x.id=f.file_id AND x.status='ok' "
                          "GROUP BY p.id HAVING (n>=? OR (p.name IS NOT NULL AND p.name<>'')) AND (p.hidden=0 OR ?) "
                          "ORDER BY (p.name IS NULL OR p.name=''), n DESC, p.id");
    s.bind(1, int64_t(min_files)); s.bind(2, int64_t(with_hidden ? 1 : 0));
    Value list = Value::array();
    while (s.step()) {
        Value p = Value::object({{"person", s.i64(0)}, {"files", s.i64(4)}, {"faces", s.i64(5)}, {"cover", s.i64(3)}, {"hidden", s.i64(2) != 0}});
        if (!s.null(1) && !s.text(1).empty()) p.set("name", s.text(1));
        list.push(p);
    }
    auto n = db_->prepare("SELECT COUNT(*) FROM faces f JOIN files x ON x.id=f.file_id AND x.status='ok'");
    n.step();
    return Value::object({{"persons", int64_t(list.size())}, {"faces", n.i64(0)}, {"list", list}});
}

static void require(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }

void Library::name_person(int64_t id, const std::string& name) {
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare("UPDATE persons SET name=? WHERE id=?");
    if (name.empty()) s.bind_null(1); else s.bind(1, name);
    s.bind(2, id).run();
    require(db_->changes() == 1, "no such person");
}

void Library::hide_person(int64_t id, bool hidden) {
    std::lock_guard<std::mutex> l(mu_);
    db_->prepare("UPDATE persons SET hidden=? WHERE id=?").bind(1, int64_t(hidden ? 1 : 0)).bind(2, id).run();
    require(db_->changes() == 1, "no such person");
}

void Library::merge_persons(int64_t from, int64_t into) {
    require(from != into, "a person cannot be merged into itself");
    std::lock_guard<std::mutex> l(mu_);
    for (int64_t id : {from, into}) {
        auto s = db_->prepare("SELECT 1 FROM persons WHERE id=?");
        s.bind(1, id);
        require(s.step(), "no such person: " + std::to_string(id));
    }
    Transaction t(*db_);
    // the faces move, as the user said: kept there by later clustering
    db_->prepare("UPDATE faces SET person_id=?, locked=1 WHERE person_id=?").bind(1, into).bind(2, from).run();
    // a name on the one merged away is kept when the other has none
    db_->prepare("UPDATE persons SET name=(SELECT name FROM persons WHERE id=?) WHERE id=? AND (name IS NULL OR name='')").bind(1, from).bind(2, into).run();
    db_->prepare("DELETE FROM persons WHERE id=?").bind(1, from).run();
    db_->prepare("UPDATE persons SET cover=(SELECT f.id FROM faces f WHERE f.person_id=persons.id ORDER BY f.conf * MIN(f.w * f.h, 0.05) DESC LIMIT 1) "
                 "WHERE id=?").bind(1, into).run();
    t.commit();
}

void Library::remove_face(int64_t face_id) {
    std::lock_guard<std::mutex> l(mu_);
    db_->prepare("UPDATE faces SET person_id=-1, locked=1 WHERE id=?").bind(1, face_id).run();
    require(db_->changes() == 1, "no such face");
    db_->exec("UPDATE persons SET cover=(SELECT f.id FROM faces f WHERE f.person_id=persons.id ORDER BY f.conf * MIN(f.w * f.h, 0.05) DESC LIMIT 1) "
              "WHERE cover NOT IN (SELECT id FROM faces WHERE person_id=persons.id)");
}

std::string Library::face_crop(int64_t face_id) {
    std::lock_guard<std::mutex> l(mu_);
    auto s = db_->prepare("SELECT crop FROM faces WHERE id=?");
    s.bind(1, face_id);
    return s.step() ? s.text(0) : "";
}

}  // namespace kp
