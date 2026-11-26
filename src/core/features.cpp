// features.cpp — perceptual hashes, sharpness and exposure from a small picture.
#include "core/features.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace kp {

static std::vector<float> gray_of(const Image& img) {
    std::vector<float> g(size_t(img.w) * img.h);
    for (size_t i = 0; i < g.size(); i++) {
        const uint8_t* p = &img.rgb[i * 3];
        g[i] = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
    }
    return g;
}

// the gray picture shrunk to exactly w x h (area average)
static std::vector<float> gray_at(const Image& img, int w, int h) {
    std::vector<float> g = gray_of(img), out(size_t(w) * h, 0.f);
    std::vector<float> cnt(out.size(), 0.f);
    for (int y = 0; y < img.h; y++) {
        const int oy = std::min(h - 1, y * h / img.h);
        for (int x = 0; x < img.w; x++) {
            const int ox = std::min(w - 1, x * w / img.w);
            out[size_t(oy) * w + ox] += g[size_t(y) * img.w + x];
            cnt[size_t(oy) * w + ox] += 1;
        }
    }
    for (size_t i = 0; i < out.size(); i++) out[i] = cnt[i] > 0 ? out[i] / cnt[i] : 0;
    return out;
}

static uint64_t phash_of(const Image& img) {
    const int N = 32;
    std::vector<float> g = gray_at(img, N, N);
    static std::vector<double> cosv = [] {
        std::vector<double> c(32 * 32);
        for (int k = 0; k < 32; k++) for (int n = 0; n < 32; n++) c[size_t(k) * 32 + n] = std::cos(M_PI / 32 * (n + 0.5) * k);
        return c;
    }();
    // the 8 x 8 lowest frequencies of the 2-D DCT
    double tmp[8][32], d[8][8];
    for (int k = 0; k < 8; k++)
        for (int y = 0; y < N; y++) { double s = 0; for (int x = 0; x < N; x++) s += g[size_t(y) * N + x] * cosv[size_t(k) * 32 + x]; tmp[k][y] = s; }
    for (int ku = 0; ku < 8; ku++)
        for (int kv = 0; kv < 8; kv++) { double s = 0; for (int y = 0; y < N; y++) s += tmp[kv][y] * cosv[size_t(ku) * 32 + y]; d[ku][kv] = s; }
    std::vector<double> v;
    for (int a = 0; a < 8; a++) for (int b = 0; b < 8; b++) if (a || b) v.push_back(d[a][b]);
    std::vector<double> sorted = v;
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
    const double med = sorted[sorted.size() / 2];
    uint64_t h = 0;
    int bit = 0;
    for (int a = 0; a < 8; a++) for (int b = 0; b < 8; b++) { if (!a && !b) continue; if (d[a][b] > med) h |= 1ull << bit; bit++; }
    // the 64th bit: whether the picture is brighter than mid grey (the DC term)
    if (d[0][0] / (N * N) > 127.5) h |= 1ull << 63;
    return h;
}

static uint64_t dhash_of(const Image& img) {
    std::vector<float> g = gray_at(img, 9, 8);
    uint64_t h = 0;
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) if (g[size_t(y) * 9 + x] < g[size_t(y) * 9 + x + 1]) h |= 1ull << (y * 8 + x);
    return h;
}

Features compute_features(const Image& img) {
    Features f;
    if (img.empty()) return f;
    f.phash = phash_of(img);
    f.dhash = dhash_of(img);
    const Image s = resize_fit(img, 320);
    std::vector<float> g = gray_of(s);
    double sum = 0, sum2 = 0;
    size_t dark = 0, bright = 0;
    for (float v : g) { sum += v; sum2 += double(v) * v; dark += v < 20; bright += v > 245; }
    const double n = double(g.size());
    f.brightness = sum / n;
    f.contrast = std::sqrt(std::max(0.0, sum2 / n - f.brightness * f.brightness));
    f.dark_frac = dark / n;
    f.bright_frac = bright / n;
    // The Laplacian's variance in blocks of 32 x 32, and the mean of the sharpest tenth of them (three at least): a picture
    // in focus has sharp edges somewhere even when most of it is plain (a white wall), a blurred one has none anywhere.
    const int B = 32;
    std::vector<double> blocks;
    for (int by = 0; by < s.h; by += B)
        for (int bx = 0; bx < s.w; bx += B) {
            double ls = 0, ls2 = 0;
            size_t m = 0;
            for (int y = std::max(1, by); y < std::min(s.h - 1, by + B); y++)
                for (int x = std::max(1, bx); x < std::min(s.w - 1, bx + B); x++) {
                    const size_t i = size_t(y) * s.w + x;
                    const double l = 4 * g[i] - g[i - 1] - g[i + 1] - g[i - s.w] - g[i + s.w];
                    ls += l; ls2 += l * l; m++;
                }
            if (m >= 64) { const double mean = ls / m; blocks.push_back(ls2 / m - mean * mean); }
        }
    if (!blocks.empty()) {
        std::sort(blocks.rbegin(), blocks.rend());
        const size_t k = std::min(blocks.size(), std::max<size_t>(3, blocks.size() / 10));
        double sum = 0;
        for (size_t i = 0; i < k; i++) sum += blocks[i];
        f.sharpness = sum / double(k);
    }
    return f;
}

}  // namespace kp
