// groups.cpp — Library::regroup: exact copies, near duplicates (bursts, re-saves, the same shot twice), the best of each
// group, and what is suggested for deletion and why. Runs over the whole catalogue after every scan or move; with 100 000
// files it takes well under a second.
#include <algorithm>
#include <climits>
#include <cmath>
#include <numeric>
#include <unordered_map>
#include "core/analyze.hpp"
#include "core/features.hpp"
#include "core/library.hpp"

namespace kp {

namespace {
struct Row {
    int64_t id, size, taken, mtime, created;
    std::string hash, rel, ext;
    bool video;
    uint64_t phash, dhash;
    uint32_t flags;
    int w, h;
    double sharpness, duration;
    // what the catalogue holds now, to write back only what changes
    int64_t cur_group;
    std::string cur_kind, cur_reason;
    bool cur_best, cur_suggest;
};
struct Dsu {
    std::vector<int> p;
    explicit Dsu(size_t n) : p(n) { std::iota(p.begin(), p.end(), 0); }
    int find(int x) { while (p[size_t(x)] != x) x = p[size_t(x)] = p[size_t(p[size_t(x)])]; return x; }
    void join(int a, int b) { a = find(a); b = find(b); if (a != b) p[size_t(std::max(a, b))] = std::min(a, b); }
};
// near duplicates: how many of the 64 bits may differ, and how far apart in time two pictures may be taken
constexpr int kNearBits = 6, kNearBitsScreenshot = 2;
constexpr int64_t kNearSeconds = 3600;
}  // namespace

// Pictures taken seconds apart (a burst, the same shot twice with the hand moved) may differ more: measured on iPhone
// pictures, such pairs differ by 8 to 12 bits, while different scenes shot minutes apart differ by 12 and more.
static int allowed_bits(const Row& a, const Row& b, int& dbits) {
    const bool shots = (a.flags & kScreenshot) && (b.flags & kScreenshot);
    if (shots) { dbits = 4; return kNearBitsScreenshot; }
    const bool dated = !(a.flags & kNoDate) && !(b.flags & kNoDate);
    const int64_t dt = dated ? std::llabs(a.taken - b.taken) : INT64_MAX;
    if (dt <= 10) { dbits = 16; return 12; }
    if (dt <= 60) { dbits = 15; return 9; }
    dbits = 14;
    return kNearBits;
}

static bool near_dup(const Row& a, const Row& b) {
    if (a.video != b.video) return false;
    if (((a.flags & kScreenshot) != 0) != ((b.flags & kScreenshot) != 0)) return false;
    int dbits = 0;
    const int bits = allowed_bits(a, b, dbits);
    if (hamming(a.phash, b.phash) > bits) return false;
    if (hamming(a.dhash, b.dhash) > dbits) return false;
    // the same shape: a crop or a rotated copy is a different picture
    const double ra = double(a.w) / std::max(1, a.h), rb = double(b.w) / std::max(1, b.h);
    if (std::abs(ra - rb) > 0.05 * std::max(ra, rb)) return false;
    const bool dated = !(a.flags & kNoDate) && !(b.flags & kNoDate);
    if (dated && std::llabs(a.taken - b.taken) > kNearSeconds) return false;
    if (a.video && std::abs(a.duration - b.duration) > 1.0) return false;
    return true;
}

int Library::regroup() {
    std::lock_guard<std::mutex> l(mu_);
    std::vector<Row> rows;
    {
        auto s = db_->prepare("SELECT id,size,taken,mtime,hash,kind,rel,ext,phash,dhash,flags,width,height,sharpness,duration,"
                              "group_id,group_kind,best,suggest,reason,COALESCE(created,0) FROM files WHERE status='ok' ORDER BY id");
        while (s.step())
            rows.push_back(Row{s.i64(0), s.i64(1), s.i64(2), s.i64(3), s.i64(20), s.text(4), s.text(6), s.text(7), s.text(5) == "video", uint64_t(s.i64(8)),
                               uint64_t(s.i64(9)), uint32_t(s.i64(10)), int(s.i64(11)), int(s.i64(12)), s.f64(13), s.f64(14),
                               s.null(15) ? 0 : s.i64(15), s.text(16), s.text(19), s.i64(17) != 0, s.i64(18) != 0});
    }
    const size_t n = rows.size();
    Dsu dsu(n);
    // exact copies
    std::unordered_map<std::string, int> by_hash;
    for (size_t i = 0; i < n; i++) {
        if (rows[i].hash.empty()) continue;
        auto it = by_hash.find(rows[i].hash);
        if (it == by_hash.end()) by_hash[rows[i].hash] = int(i); else dsu.join(it->second, int(i));
    }
    // Near duplicates. Dated pictures are compared with those taken within the hour after them, in the order taken (the
    // time rule allows nothing further apart). Pictures without a date (screenshots, saved pictures, copies whose
    // metadata was stripped) are compared with everything, through buckets: two hashes within 7 bits agree on at least
    // one of their eight bytes, so only pictures sharing a byte value at a byte position are compared. Dark and
    // featureless pictures (pocket shots) all look alike: left out. 100 000 files: well under a second.
    auto usable = [&](const Row& r) { return r.phash != 0 && !(r.flags & kDark) && r.sharpness >= 1.0; };
    std::vector<int> by_time;
    for (size_t i = 0; i < n; i++) if (usable(rows[i]) && !(rows[i].flags & kNoDate)) by_time.push_back(int(i));
    std::sort(by_time.begin(), by_time.end(), [&](int a, int b) { return rows[size_t(a)].taken < rows[size_t(b)].taken; });
    for (size_t x = 0; x < by_time.size(); x++) {
        const Row& ra = rows[size_t(by_time[x])];
        for (size_t y = x + 1; y < by_time.size() && rows[size_t(by_time[y])].taken - ra.taken <= kNearSeconds; y++) {
            const int a = by_time[x], b = by_time[y];
            if (hamming(ra.phash, rows[size_t(b)].phash) > 12) continue;          // the most any rule allows: cheap test first
            if (dsu.find(a) != dsu.find(b) && near_dup(ra, rows[size_t(b)])) dsu.join(a, b);
        }
    }
    std::vector<std::vector<int>> bucket(8 * 256);
    for (size_t i = 0; i < n; i++) {
        if (!usable(rows[i])) continue;
        for (int b = 0; b < 8; b++) bucket[size_t(b) * 256 + ((rows[i].phash >> (8 * b)) & 0xFF)].push_back(int(i));
    }
    for (size_t i = 0; i < n; i++) {
        if (!usable(rows[i]) || !(rows[i].flags & kNoDate)) continue;
        for (int b = 0; b < 8; b++)
            for (int j : bucket[size_t(b) * 256 + ((rows[i].phash >> (8 * b)) & 0xFF)]) {
                if (j == int(i) || hamming(rows[i].phash, rows[size_t(j)].phash) > kNearBits) continue;
                if (dsu.find(int(i)) != dsu.find(j) && near_dup(rows[i], rows[size_t(j)])) dsu.join(int(i), j);
            }
    }
    std::unordered_map<int, std::vector<int>> groups;
    for (size_t i = 0; i < n; i++) groups[dsu.find(int(i))].push_back(int(i));

    struct Out { int64_t group = 0; std::string kind; bool best = false, suggest = false; std::string reason; };
    std::vector<Out> out(n);
    int count = 0;
    for (auto& [root, m] : groups) {
        if (m.size() < 2) continue;
        count++;
        bool all_same = true;
        for (int i : m) all_same = all_same && rows[size_t(i)].hash == rows[size_t(m[0])].hash;
        const std::string kind = all_same ? "exact" : "similar";
        // the one kept: among those with at least 70% of the most pixels, the sharpest; then the largest file; then the
        // earliest. Exact copies: the one written to the disk first, wherever it is (the original; see first_copy()).
        int best = m[0];
        if (all_same) {
            for (int i : m) {
                const Row& a = rows[size_t(i)];
                const Row& b = rows[size_t(best)];
                if (first_copy(a.created, a.rel, a.mtime, a.id, b.created, b.rel, b.mtime, b.id)) best = i;
            }
        } else {
            int64_t maxpx = 0;
            for (int i : m) maxpx = std::max<int64_t>(maxpx, int64_t(rows[size_t(i)].w) * rows[size_t(i)].h);
            bool first = true;
            for (int i : m) {
                const Row& a = rows[size_t(i)];
                if (int64_t(a.w) * a.h * 10 < maxpx * 7) continue;
                const Row& b = rows[size_t(best)];
                if (first || a.sharpness > b.sharpness * 1.02 || (a.sharpness >= b.sharpness * 0.98 && (a.size > b.size || (a.size == b.size && a.taken < b.taken)))) best = i;
                first = false;
            }
        }
        const int64_t gid = rows[size_t(m[0])].id;
        for (int i : m) {
            Out& o = out[size_t(i)];
            o.group = gid; o.kind = kind; o.best = i == best;
            if (i == best) continue;
            o.suggest = true;
            const Row& b = rows[size_t(best)];
            if (rows[size_t(i)].hash == b.hash) o.reason = "an exact copy of " + b.rel;
            else {
                char buf[64];
                snprintf(buf, sizeof buf, " (sharpness %.0f against %.0f)", rows[size_t(i)].sharpness, b.sharpness);
                o.reason = "nearly the same as " + b.rel + (rows[size_t(i)].sharpness < b.sharpness ? std::string(buf) : std::string(" (that one is larger or older)"));
            }
        }
    }
    // pictures not worth keeping on their own: accidental (blurry and dark), very blurry, videos under 1.5 s
    for (size_t i = 0; i < n; i++) {
        Out& o = out[i];
        if (o.suggest || o.best) continue;
        const Row& r = rows[i];
        if (r.flags & kScreenshot) continue;
        if ((r.flags & kBlurry) && (r.flags & kDark)) { o.suggest = true; o.reason = "blurry and dark: most likely taken by accident"; }
        else if (!r.video && r.sharpness < kVeryBlurryBelow) { o.suggest = true; o.reason = "very blurry"; }
        else if (r.flags & kShortVideo) { o.suggest = true; o.reason = "a video under 1.5 s"; }
    }
    // written back only where something changed: after a move to the trash, a handful of rows
    std::vector<size_t> changed;
    for (size_t i = 0; i < n; i++) {
        const Out& o = out[i];
        const Row& r = rows[i];
        if (r.cur_group != o.group || (o.group && r.cur_kind != o.kind) || r.cur_best != o.best || r.cur_suggest != o.suggest || r.cur_reason != o.reason)
            changed.push_back(i);
    }
    Transaction t(*db_);
    // files no longer ok (trashed, missing) keep no group
    db_->exec("UPDATE files SET group_id=NULL, group_kind=NULL, best=0, suggest=0, reason=NULL WHERE status<>'ok' AND (group_id IS NOT NULL OR suggest<>0)");
    auto u = db_->prepare("UPDATE files SET group_id=?, group_kind=?, best=?, suggest=?, reason=? WHERE id=?");
    for (size_t i : changed) {
        const Out& o = out[i];
        if (o.group) { u.bind(1, o.group); u.bind(2, o.kind); } else { u.bind_null(1); u.bind_null(2); }
        u.bind(3, o.best ? 1 : 0); u.bind(4, o.suggest ? 1 : 0);
        if (o.reason.empty()) u.bind_null(5); else u.bind(5, o.reason);
        u.bind(6, rows[i].id);
        u.run();
    }
    t.commit();
    assign_places_unlocked();
    regroup_events_unlocked();
    return count;
}

}  // namespace kp
