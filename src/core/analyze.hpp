// analyze.hpp — everything one scan learns about one file: hash, size, date, camera, place, perceptual hashes, sharpness,
// exposure, what kind of picture it is, and its thumbnail (written to the catalogue's thumbnail folder).
#pragma once
#include <string>
#include "core/image.hpp"
#include "core/library.hpp"

namespace kp {

struct Tools { std::string ffmpeg, ffprobe; };          // empty: videos (and gif, bmp, tiff) are listed without pictures
Tools find_tools();

// Long side of the thumbnails (WebP) and of the previews made when a picture is opened.
constexpr int kThumbLong = 400;
constexpr int kPreviewLong = 1600;

// Fills `f` from the file at f.path (f.root_id, f.rel, f.size, f.mtime already set). Never throws: a file that cannot be
// read or decoded comes back with status "error" and the reason.
// reuse: a content the catalogue already holds takes that file's analysis (false: everything looked at again, --force)
void analyze(FileInfo& f, Library& lib, const Tools& tools, bool reuse = true);

// The preview of a catalogued file, made on first request (photos decoded whole, videos through ffmpeg).
bool make_preview(const std::string& path, const std::string& ext, const std::string& kind, const std::string& out_path, const Tools& tools,
                  std::string& error);

// One frame of a video at `at` seconds, its long side at most long_side (ffmpeg).
bool video_frame(const std::string& path, double at, int long_side, const Tools& tools, Image& img, std::string& error);

// Thresholds of the flags (here so that `explain` can quote them)
constexpr double kBlurryBelow = 450.0;         // sharpness under this: blurry (iPhone pictures: median 2700, blurred ones 300-400)
constexpr double kVeryBlurryBelow = 200.0;
constexpr double kDarkMeanBelow = 35.0;        // mean luma under this, and most pixels dark
constexpr double kBrightFracOver = 0.45;      // share of blown-out pixels over this: overexposed
constexpr int kTinyLongBelow = 640;            // long side under this: tiny
constexpr double kShortVideoUnder = 1.5;       // seconds

}  // namespace kp
