// features.hpp — numbers computed from a small picture: perceptual hashes (near duplicates), sharpness, exposure.
#pragma once
#include <cstdint>
#include "core/image.hpp"

namespace kp {

struct Features {
    uint64_t phash = 0;          // 64-bit DCT hash: near duplicates differ in few bits
    uint64_t dhash = 0;          // 64-bit gradient hash: a second opinion
    double sharpness = 0;        // variance of the Laplacian at 320 px on the long side, in its sharpest blocks: low is blurry
    double brightness = 0;       // mean luma, 0..255
    double dark_frac = 0;        // share of pixels under 20
    double bright_frac = 0;      // share of pixels over 245
    double contrast = 0;         // luma standard deviation
};

Features compute_features(const Image& img);
inline int hamming(uint64_t a, uint64_t b) { return __builtin_popcountll(a ^ b); }

}  // namespace kp
