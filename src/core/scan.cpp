// scan.cpp — the scan: walk, compare with the catalogue, analyse in a pool of threads, save in batches.
#include "core/scan.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>
#include "core/analyze.hpp"
#include "core/image.hpp"
#include "platform/platform.hpp"

namespace kp {

using Clock = std::chrono::steady_clock;
static double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

static std::string ext_of(const std::string& path) {
    const size_t dot = path.find_last_of('.'), slash = path.find_last_of("\\/");
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
    std::string e = path.substr(dot + 1);
    for (auto& c : e) c = char(std::tolower((unsigned char)c));
    return e;
}

// A Lomorage library (<user>\Photos\master: the photos, preview: the thumbnails it makes of each, 75 to 640 pixels, jpg
// and webp): the thumbnails are not photos of their own, and would all be near duplicates of their photo.
static bool thumbnails_of_another_program(const std::string& dir) {
    const size_t cut = dir.find_last_of(platform::separator());
    if (cut == std::string::npos) return false;
    std::string name = dir.substr(cut + 1);
    for (auto& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (name != "preview") return false;
    const std::string parent = dir.substr(0, cut);
    return platform::is_dir(parent + platform::native("/master")) && (platform::is_dir(parent + platform::native("/lomodTrash")) || platform::exists(parent.substr(0, parent.find_last_of(platform::separator())) + platform::native("/assets.db")));
}

// Once per catalogue: versions before 2026-12 gave a HEIC with no GPS in its EXIF the coordinates left over from another
// file. Every HEIC with coordinates has its EXIF read again (only that part of the file, no decoding); those with none
// lose the coordinates and the place. Files that cannot be read now keep theirs; a stopped check is done again next time.
static int64_t check_heic_gps(Library& lib, int threads, std::atomic<bool>* stop) {
    const auto files = lib.heic_with_gps();
    std::atomic<size_t> next{0};
    std::mutex mu;
    std::vector<int64_t> stray;
    std::vector<std::thread> pool;
    for (int t = 0; t < std::max(1, std::min(threads, 8)); t++)
        pool.emplace_back([&] {
            for (size_t k; (k = next++) < files.size();) {
                if (stop && stop->load()) return;
                std::string err;
                if (heif_has_gps(files[k].second, err) == 0) { std::lock_guard<std::mutex> l(mu); stray.push_back(files[k].first); }
            }
        });
    for (auto& t : pool) t.join();
    const int64_t n = lib.clear_gps(stray);
    if (!(stop && stop->load())) lib.set_setting("heic_gps_checked", "1");
    if (n) lib.log("scan", "HEIC GPS check", std::to_string(n) + " files with no GPS in their EXIF had stray coordinates: taken off, with the place");
    return n;
}

ScanReport scan(Library& lib, const ScanOptions& opt, const std::function<void(const ScanProgress&)>& progress) {
    ScanReport rep;
    const auto t0 = Clock::now();
    // this scan's mark on every file it sees; what is not marked is gone. Later than the previous scan's even when both
    // fall in one millisecond (small folders on a fast machine): else a file removed in between kept its mark
    const int64_t scan_ms = std::max<int64_t>(platform::now_ms(), std::atoll(lib.setting("last_scan_ms", "0").c_str()) + 1);
    lib.set_setting("last_scan_ms", std::to_string(scan_ms));
    const Tools tools = find_tools();
    // files that could not be read are tried again when what reads them changed (a newer libheif, ffmpeg installed)
    const std::string readers = decoder_versions() + (tools.ffmpeg.empty() ? ", no ffmpeg" : ", ffmpeg");
    const std::string trash = lib.setting("trash_dir");
    const std::vector<std::string> skip = {lib.data(), trash.empty() ? std::string("|") : trash};

    // 1. what to analyse
    std::vector<FileInfo> todo;
    std::vector<int64_t> seen;
    std::vector<std::pair<int64_t, int64_t>> created;    // unchanged files whose creation time the catalogue lacks or has wrong
    std::vector<int64_t> roots;
    ScanProgress pr;
    auto last = Clock::now();
    for (auto& r : opt.roots) {
        const std::string root = platform::absolute(r);
        if (!platform::is_dir(root)) throw std::runtime_error("not a folder: " + r);
        const int64_t rid = lib.root_id(root);
        roots.push_back(rid);
        auto known = lib.known(rid);
        const bool retry = opt.retry_errors || lib.setting("readers:" + std::to_string(rid)) != readers;
        platform::walk(root, skip, [&](const platform::DirEntry& e) {
            const std::string ext = ext_of(e.path);
            const bool photo = is_photo_ext(ext) || is_other_still_ext(ext), video = is_video_ext(ext);
            if (!photo && !video) { rep.skipped_other++; return; }
            // "._name.jpg": the macOS companion of name.jpg on a non-Mac disk (its metadata), not a picture
            const size_t slash = e.path.find_last_of(platform::separator());
            if (e.path.compare(slash == std::string::npos ? 0 : slash + 1, 2, "._") == 0) { rep.appledouble++; return; }
            rep.listed++;
            pr.listed++;
            auto it = known.find(platform::key_of(e.path));
            if (!opt.force && it != known.end() && it->second.size == int64_t(e.size) && it->second.mtime == e.mtime && it->second.version == kAnalysisVersion &&
                it->second.status != "trashed" && !(retry && it->second.status == "error")) {
                seen.push_back(it->second.id);
                if (it->second.created != e.created) created.push_back({it->second.id, e.created});
                rep.unchanged++;
                pr.unchanged++;
            } else {
                if (it != known.end() && it->second.status == "error") rep.retried++;
                FileInfo f;
                f.root_id = rid; f.path = e.path; f.size = e.size; f.mtime = e.mtime; f.created = e.created; f.ext = ext; f.kind = video ? "video" : "photo";
                f.rel = e.path.size() > root.size() ? e.path.substr(root.size() + (root.back() == platform::separator() ? 0 : 1)) : e.path;
                todo.push_back(std::move(f));
            }
            if (progress && since(last) > 0.5) { last = Clock::now(); pr.seconds = since(t0); progress(pr); }
        }, [&](const std::string& p, const std::string& e) { if (rep.error_samples.size() < 20) rep.error_samples.push_back({p, "cannot read the folder: " + e}); },
        [&](const std::string& dir) {
            if (!thumbnails_of_another_program(dir)) return false;
            rep.skipped_dirs.push_back(dir);
            return true;
        });
    }
    // what an earlier scan took from those folders goes
    for (auto& d : rep.skipped_dirs) rep.forgotten += lib.forget_under(d);
    if (rep.forgotten) lib.prune_thumbs();
    lib.touch_seen(seen, scan_ms);
    lib.forget_appledouble();                  // the "._" files an older version catalogued
    lib.set_created(created);                  // the first scan with this version fills them in for the whole catalogue
    rep.walk_seconds = since(t0);
    pr.walking = false;
    pr.todo = int64_t(todo.size());

    // 2. analysis: photos on every thread, videos (ffmpeg, itself threaded) on a few. Results are saved by this thread.
    const int threads = opt.threads > 0 ? opt.threads : int(std::max(1u, std::thread::hardware_concurrency()));
    std::mutex mu;
    std::condition_variable cv;
    std::deque<FileInfo> done;
    std::atomic<size_t> next_photo{0}, next_video{0};
    std::vector<size_t> photos, videos;
    for (size_t i = 0; i < todo.size(); i++) (todo[i].kind == "video" ? videos : photos).push_back(i);
    std::atomic<int> running{0};
    auto worker = [&](std::vector<size_t>& list, std::atomic<size_t>& next) {
        for (;;) {
            if (opt.stop && opt.stop->load()) break;
            const size_t k = next++;
            if (k >= list.size()) break;
            FileInfo f = std::move(todo[list[k]]);
            analyze(f, lib, tools, !opt.force);
            std::lock_guard<std::mutex> l(mu);
            done.push_back(std::move(f));
            cv.notify_one();
        }
        std::lock_guard<std::mutex> l(mu);
        running--;
        cv.notify_one();
    };
    std::vector<std::thread> pool;
    const int vthreads = videos.empty() ? 0 : std::max(1, std::min(opt.video_threads, threads));
    running = threads + vthreads;
    for (int i = 0; i < threads; i++) pool.emplace_back(worker, std::ref(photos), std::ref(next_photo));
    for (int i = 0; i < vthreads; i++) pool.emplace_back(worker, std::ref(videos), std::ref(next_video));
    std::vector<FileInfo> batch;
    auto flush = [&] {
        for (auto& f : batch) {
            rep.analysed++;
            if (f.reused_from && f.status == "ok") rep.reused++;
            if (f.status != "ok") {
                rep.errors++;
                if (rep.error_samples.size() < 20) rep.error_samples.push_back({f.path, f.error});
                lib.log("scan", f.path, f.error);
            }
            else if (f.kind == "video") rep.videos++; else rep.photos++;
        }
        lib.save(batch);
        batch.clear();
    };
    auto last_save = Clock::now();
    for (;;) {
        std::unique_lock<std::mutex> l(mu);
        cv.wait_for(l, std::chrono::milliseconds(300), [&] { return !done.empty() || running == 0; });
        while (!done.empty()) { batch.push_back(std::move(done.front())); done.pop_front(); }
        const bool finished = running == 0 && done.empty();
        l.unlock();
        pr.done = rep.analysed + int64_t(batch.size());
        pr.errors = rep.errors;
        for (auto& f : batch) if (f.status != "ok") pr.errors++;
        if (batch.size() >= 200 || (!batch.empty() && since(last_save) > 2.0) || finished) { flush(); last_save = Clock::now(); }
        if (progress && since(last) > 0.5) { last = Clock::now(); pr.seconds = since(t0); progress(pr); }
        if (finished) break;
    }
    for (auto& t : pool) t.join();
    rep.stopped = opt.stop && opt.stop->load() && rep.analysed < int64_t(todo.size());
    // 3. what is gone, then groups and suggestions over everything (a stopped scan keeps both as they were)
    if (!rep.stopped) {
        for (auto rid : roots) rep.missing += lib.mark_missing(rid, scan_ms);
        for (auto rid : roots) lib.set_setting("readers:" + std::to_string(rid), readers);
        if (lib.setting("heic_gps_checked") != "1") rep.gps_cleared = check_heic_gps(lib, threads, opt.stop);
        rep.groups = lib.regroup();
    }
    rep.seconds = since(t0);
    if (progress) { pr.done = rep.analysed; pr.seconds = rep.seconds; progress(pr); }
    return rep;
}

}  // namespace kp
