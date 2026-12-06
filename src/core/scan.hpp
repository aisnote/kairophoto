// scan.hpp — walking folders and analysing what is new or changed, in parallel; resumable (stop it any time).
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#include "core/library.hpp"

namespace kp {

struct ScanOptions {
    std::vector<std::string> roots;
    int threads = 0;                     // 0: one per hardware thread
    int video_threads = 2;               // ffmpeg runs at once at most this many times
    bool force = false;                  // analyse every file again
    bool retry_errors = false;           // files that could not be read last time: tried again (else only when they change
                                         // or the decoders built in, or ffmpeg, changed since that folder's last scan)
    std::atomic<bool>* stop = nullptr;   // set to stop early: what is done is kept
};

struct ScanProgress {
    int64_t listed = 0, unchanged = 0, todo = 0, done = 0, errors = 0;
    double seconds = 0;
    bool walking = true;
};

struct ScanReport {
    int64_t listed = 0, unchanged = 0, analysed = 0, photos = 0, videos = 0, errors = 0, missing = 0, skipped_other = 0;
    int64_t reused = 0;                      // of those analysed: content already in the catalogue, its analysis taken (no decoding)
    int64_t appledouble = 0;                 // macOS "._" companion files: not pictures, left out (and taken out of the catalogue)
    int64_t retried = 0;                     // files that could not be read, tried again (--retry-errors, or the decoders changed)
    int64_t gps_cleared = 0;                 // once: HEIC files given stray coordinates by an older version, taken off
    int groups = 0;
    double seconds = 0, walk_seconds = 0;
    bool stopped = false;
    std::vector<std::pair<std::string, std::string>> error_samples;   // path, reason (first ones)
    std::vector<std::string> skipped_dirs;   // folders of another program's thumbnails (Lomorage's preview), not catalogued
    int64_t forgotten = 0;                   // files of those folders taken out of the catalogue
};

ScanReport scan(Library& lib, const ScanOptions& opt, const std::function<void(const ScanProgress&)>& progress);

}  // namespace kp
