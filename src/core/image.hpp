// image.hpp — pictures in memory: decoding (small and fast for the scan, whole for previews), resizing, WebP output.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace kp {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgb;                 // w * h * 3, rows top to bottom
    bool empty() const { return w <= 0 || h <= 0; }
};

// What decoding learns besides the pixels.
struct Decoded {
    Image img;                                // as shown (orientation applied)
    int full_w = 0, full_h = 0;               // the picture's own size, as shown
    std::string exif;                         // an EXIF block ("Exif\0\0" + TIFF) when the container keeps it apart (HEIC)
    bool used_thumbnail = false;              // the container's own small picture was used (HEIC)
};

// For the scan: a picture whose long side is at least min_long when the source is that large, decoded the cheapest way
// (JPEG scaled while decoding; HEIC from its embedded thumbnail when that is big enough). `ext` is lower case, no dot.
bool decode_small(const std::string& ext, const std::string& bytes, int min_long, Decoded& out, std::string& error);
// The whole picture (previews), orientation applied.
bool decode_full(const std::string& ext, const std::string& bytes, Decoded& out, std::string& error);
bool decode_png(const std::string& bytes, Image& out, std::string& error);
std::string sniff_format(const std::string& bytes);   // "jpg", "png", "webp", "heic", "avif", "gif", "bmp", "tiff", or ""
// A HEIC/HEIF file's EXIF block alone, read from the file without decoding the picture: 1 it has GPS coordinates, 0 it
// has none, -1 it could not be read (error says why).
int heif_has_gps(const std::string& path, std::string& error);
// The versions of the picture decoders built in ("libheif 1.23.7 ..."): files that could not be read are tried again
// when these change.
std::string decoder_versions();

bool is_photo_ext(const std::string& ext);    // decoded here
bool is_video_ext(const std::string& ext);    // through ffmpeg
bool is_other_still_ext(const std::string& ext);   // still pictures decoded through ffmpeg (gif, bmp, tiff)

Image resize_fit(const Image& src, int max_long);  // area average; never enlarges
Image crop(const Image& src, int x, int y, int w, int h);      // the part inside the picture
Image orient(const Image& src, int exif_orientation);   // 1..8
std::string encode_webp(const Image& img, float quality);
// A baseline JPEG as cameras write it (JFIF, 4:2:0), without metadata; "" when it fails. For pictures people save: phones'
// photo apps do not show every kind of JPEG well (ffmpeg's 4:4:4 came out blurred in the iPhone's Photos).
std::string encode_jpeg(const Image& img, int quality);

}  // namespace kp
