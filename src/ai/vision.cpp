// vision.cpp — CLIP (pictures and texts) and the face detector, on top of Net.
#include "ai/vision.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include "platform/platform.hpp"

namespace kp::ai {

Image resize_exact(const Image& src, int w, int h) {
    Image d;
    d.w = w; d.h = h;
    d.rgb.resize(size_t(w) * h * 3);
    const double sx = double(src.w) / w, sy = double(src.h) / h;
    for (int y = 0; y < h; y++) {
        const double fy = std::clamp((y + 0.5) * sy - 0.5, 0.0, double(src.h - 1));
        const int y0 = int(fy), y1 = std::min(src.h - 1, y0 + 1);
        const double wy = fy - y0;
        for (int x = 0; x < w; x++) {
            const double fx = std::clamp((x + 0.5) * sx - 0.5, 0.0, double(src.w - 1));
            const int x0 = int(fx), x1 = std::min(src.w - 1, x0 + 1);
            const double wx = fx - x0;
            for (int c = 0; c < 3; c++) {
                auto at = [&](int xx, int yy) { return double(src.rgb[(size_t(yy) * src.w + xx) * 3 + c]); };
                const double v = (at(x0, y0) * (1 - wx) + at(x1, y0) * wx) * (1 - wy) + (at(x0, y1) * (1 - wx) + at(x1, y1) * wx) * wy;
                d.rgb[(size_t(y) * w + x) * 3 + c] = uint8_t(std::clamp(v + 0.5, 0.0, 255.0));
            }
        }
    }
    return d;
}

static void normalise(std::vector<float>& v) {
    double s = 0;
    for (float x : v) s += double(x) * x;
    const float k = s > 0 ? float(1.0 / std::sqrt(s)) : 0.f;
    for (auto& x : v) x *= k;
}

// ---------------------------------------------------------------------------------------------------------- tokenizer
// UTF-8 -> code points (invalid bytes dropped)
static std::vector<uint32_t> decode_utf8(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = s[i];
        uint32_t cp;
        int n;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; n = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; n = 3; }
        else if ((c >> 3) == 30) { cp = c & 0x07; n = 4; }
        else { i++; continue; }
        if (i + n > s.size()) break;
        for (int k = 1; k < n; k++) cp = (cp << 6) | (s[i + k] & 0x3F);
        out.push_back(cp);
        i += size_t(n);
    }
    return out;
}
static std::string encode_utf8(uint32_t cp) {
    std::string o;
    if (cp < 0x80) o += char(cp);
    else if (cp < 0x800) { o += char(0xC0 | (cp >> 6)); o += char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += char(0xE0 | (cp >> 12)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
    else { o += char(0xF0 | (cp >> 18)); o += char(0x80 | ((cp >> 12) & 0x3F)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
    return o;
}
static bool is_cjk(uint32_t c) {
    return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x20000 && c <= 0x2A6DF) || (c >= 0x2A700 && c <= 0x2B73F) ||
           (c >= 0x2B740 && c <= 0x2B81F) || (c >= 0x2B820 && c <= 0x2CEAF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x2F800 && c <= 0x2FA1F);
}
static bool is_space(uint32_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x3000 || c == 0xA0 || (c >= 0x2000 && c <= 0x200A); }
static bool is_punct(uint32_t c) {
    if ((c >= 33 && c <= 47) || (c >= 58 && c <= 64) || (c >= 91 && c <= 96) || (c >= 123 && c <= 126)) return true;
    return (c >= 0x2010 && c <= 0x205E) || (c >= 0x3001 && c <= 0x303F) || (c >= 0xFF01 && c <= 0xFF0F) || (c >= 0xFF1A && c <= 0xFF20) ||
           (c >= 0xFF3B && c <= 0xFF40) || (c >= 0xFF5B && c <= 0xFF65) || c == 0xB7;
}
// Latin letters with accents -> without (the tokenizer strips accents when it lower-cases)
static uint32_t fold(uint32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c >= 0xC0 && c <= 0xFF) {
        static const char* m = "aaaaaaaceeeeiiiidnooooo/ouuuuyps" "aaaaaaaceeeeiiiidnooooo/ouuuuypy";
        const char r = m[c - 0xC0];
        if (r != '/' && c != 0xC6 && c != 0xE6 && c != 0xDF && c != 0xDE && c != 0xFE && c != 0xD0 && c != 0xF0) return uint32_t(r);
    }
    return c;
}

Tokenizer::Tokenizer(const std::string& path) {
    std::string text, err;
    if (!platform::read_file(path, text, err)) throw std::runtime_error("cannot read " + path + ": " + err);
    int64_t id = 0;
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string w = text.substr(p, e - p);
        if (!w.empty() && w.back() == '\r') w.pop_back();
        vocab_.emplace(w, id++);
        p = e + 1;
    }
    auto get = [&](const char* k, int64_t d) { auto i = vocab_.find(k); return i == vocab_.end() ? d : i->second; };
    cls_ = get("[CLS]", 101); sep_ = get("[SEP]", 102); unk_ = get("[UNK]", 100);
}

void Tokenizer::encode(const std::string& text, int context, std::vector<int64_t>& ids, std::vector<int64_t>& mask) const {
    // basic tokenization: control characters out, Chinese characters and punctuation as words of their own, lower case
    std::vector<std::string> words;
    std::string cur;
    auto flush = [&] { if (!cur.empty()) { words.push_back(cur); cur.clear(); } };
    for (uint32_t c : decode_utf8(text)) {
        if (c == 0 || c == 0xFFFD || (c < 32 && !is_space(c))) continue;
        if (is_space(c)) { flush(); continue; }
        if (is_cjk(c) || is_punct(c)) { flush(); words.push_back(encode_utf8(c)); continue; }
        if (c >= 0x300 && c <= 0x36F) continue;                     // combining accents
        cur += encode_utf8(fold(c));
    }
    flush();
    // word pieces: the longest prefix in the vocabulary, then "##" pieces of the rest
    std::vector<int64_t> toks;
    for (auto& w : words) {
        const std::vector<uint32_t> cps = decode_utf8(w);
        if (cps.size() > 200) { toks.push_back(unk_); continue; }
        std::vector<int64_t> pieces;
        size_t start = 0;
        bool bad = false;
        while (start < cps.size()) {
            size_t end = cps.size();
            int64_t found = -1;
            while (end > start) {
                std::string sub;
                for (size_t k = start; k < end; k++) sub += encode_utf8(cps[k]);
                if (start > 0) sub = "##" + sub;
                auto it = vocab_.find(sub);
                if (it != vocab_.end()) { found = it->second; break; }
                end--;
            }
            if (found < 0) { bad = true; break; }
            pieces.push_back(found);
            start = end;
        }
        if (bad) toks.push_back(unk_); else toks.insert(toks.end(), pieces.begin(), pieces.end());
    }
    if (int(toks.size()) > context - 2) toks.resize(size_t(context - 2));
    ids.assign(size_t(context), 0);
    mask.assign(size_t(context), 0);
    ids[0] = cls_;
    for (size_t i = 0; i < toks.size(); i++) ids[i + 1] = toks[i];
    ids[toks.size() + 1] = sep_;
    for (size_t i = 0; i < toks.size() + 2; i++) mask[i] = 1;
}

// ---------------------------------------------------------------------------------------------------------- CLIP
Clip::Clip(const std::string& dir, const std::string& device, const std::string& cache) : dir_(dir), device_(device), cache_(cache) {}

std::vector<float> Clip::image(const Image& img) {
    std::call_once(image_once_, [&] { image_ = std::make_unique<Net>(dir_ + platform::native("/image.xml"), device_, cache_); });
    // the short side to 224, the middle 224 x 224, CLIP's mean and deviation per channel, planes R, G, B
    const int S = 224;
    const double k = double(S) / std::min(img.w, img.h);
    const int w = std::max(S, int(std::lround(img.w * k))), h = std::max(S, int(std::lround(img.h * k)));
    const Image r = (w < img.w && h < img.h) ? resize_exact(resize_fit(img, std::max(w, h)), w, h) : resize_exact(img, w, h);
    const int ox = (w - S) / 2, oy = (h - S) / 2;
    static const float mean[3] = {0.48145466f, 0.4578275f, 0.40821073f}, sd[3] = {0.26862954f, 0.26130258f, 0.27577711f};
    std::vector<float> px(size_t(3) * S * S);
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++)
            for (int c = 0; c < 3; c++) px[size_t(c) * S * S + size_t(y) * S + x] = (r.rgb[(size_t(y + oy) * w + (x + ox)) * 3 + c] / 255.f - mean[c]) / sd[c];
    auto out = image_->run({Tensor{Tensor::F32, {1, 3, S, S}, px.data()}});
    std::vector<float> e = std::move(out.at(0));
    e.resize(kEmbedDim);
    normalise(e);
    return e;
}

std::vector<float> Clip::text(const std::string& t) {
    // the text encoder is loaded on first use: a scan needs only the pictures
    std::call_once(text_once_, [&] {
        tok_ = std::make_unique<Tokenizer>(dir_ + platform::native("/vocab.txt"));
        text_ = std::make_unique<Net>(dir_ + platform::native("/text.xml"), device_, cache_);
    });
    std::vector<int64_t> ids, mask;
    tok_->encode(t, kContext, ids, mask);
    auto out = text_->run({Tensor{Tensor::I64, {1, kContext}, ids.data()}, Tensor{Tensor::I64, {1, kContext}, mask.data()}});
    std::vector<float> e = std::move(out.at(0));
    e.resize(kEmbedDim);
    normalise(e);
    return e;
}

// ---------------------------------------------------------------------------------------------------------- faces
FaceDetector::FaceDetector(const std::string& xml, const std::string& device, const std::string& cache) : net_(std::make_unique<Net>(xml, device, cache)) {}

// planes B, G, R of a picture already at the network's size; 0..255
static std::vector<float> bgr_planes(const Image& r) {
    const size_t n = size_t(r.w) * r.h;
    std::vector<float> px(3 * n);
    for (size_t i = 0; i < n; i++)
        for (int c = 0; c < 3; c++) px[size_t(c) * n + i] = r.rgb[i * 3 + size_t(2 - c)];
    return px;
}

std::vector<FaceBox> FaceDetector::boxes(const Image& img, float min_conf) {
    const int S = 300;                                             // 300 x 300, stretched
    const std::vector<float> px = bgr_planes(resize_exact(img, S, S));
    auto out = net_->run({Tensor{Tensor::F32, {1, 3, S, S}, px.data()}});
    std::vector<FaceBox> r;
    const auto& d = out.at(0);                                     // 200 x [image, label, confidence, x0, y0, x1, y1]
    for (size_t i = 0; i + 7 <= d.size(); i += 7) {
        if (d[i] < 0) break;                                       // the list ends with -1
        if (d[i + 2] < min_conf) continue;
        FaceBox b{std::clamp(d[i + 3], 0.f, 1.f), std::clamp(d[i + 4], 0.f, 1.f), std::clamp(d[i + 5], 0.f, 1.f), std::clamp(d[i + 6], 0.f, 1.f), d[i + 2]};
        if (b.x1 > b.x0 && b.y1 > b.y0) r.push_back(b);
    }
    return r;
}

Faces FaceDetector::detect(const Image& img, float min_conf) {
    Faces f;
    for (auto& b : boxes(img, min_conf)) {
        f.count++;
        f.largest = std::max(f.largest, double(b.x1 - b.x0) * (b.y1 - b.y0));
    }
    return f;
}

PersonDetector::PersonDetector(const std::string& xml, const std::string& device, const std::string& cache) : net_(std::make_unique<Net>(xml, device, cache)) {}

int PersonDetector::run(const Image& img, float min_conf) { return int(find(img, min_conf).size()); }

std::vector<FaceBox> PersonDetector::find(const Image& img, float min_conf) {
    const int S = 512;                                             // 512 x 512, stretched
    const std::vector<float> px = bgr_planes(resize_exact(img, S, S));
    auto out = net_->run({Tensor{Tensor::F32, {1, 3, S, S}, px.data()}});
    const auto& d = out.at(0);                                     // 200 x [image, label, confidence, x0, y0, x1, y1]
    std::vector<FaceBox> v;
    for (size_t i = 0; i + 7 <= d.size(); i += 7) {
        if (d[i] < 0) break;                                       // the list ends with -1
        if (d[i + 2] >= min_conf && d[i + 5] > d[i + 3] && d[i + 6] > d[i + 4]) v.push_back({d[i + 3], d[i + 4], d[i + 5], d[i + 6], d[i + 2]});
    }
    return v;
}

std::vector<FaceBox> PersonDetector::boxes(const Image& img, float min_conf) {
    std::vector<FaceBox> v = find(img, min_conf);
    if (img.w < 400 || img.h < 400) return v;
    const int w = img.w * 3 / 5, h = img.h * 3 / 5;
    for (int q = 0; q < 4; q++) {
        const int x0 = (q & 1) ? img.w - w : 0, y0 = (q & 2) ? img.h - h : 0;
        for (const FaceBox& b : find(crop(img, x0, y0, w, h), min_conf))
            v.push_back({(float(x0) + b.x0 * float(w)) / float(img.w), (float(y0) + b.y0 * float(h)) / float(img.h), (float(x0) + b.x1 * float(w)) / float(img.w), (float(y0) + b.y1 * float(h)) / float(img.h), b.conf});
    }
    return v;
}

int PersonDetector::count(const Image& img, float min_conf) {
    int n = run(img, min_conf);
    if (n || img.w < 400 || img.h < 400) return n;
    const int w = img.w * 3 / 5, h = img.h * 3 / 5;
    for (int q = 0; q < 4 && !n; q++) {
        const int x0 = (q & 1) ? img.w - w : 0, y0 = (q & 2) ? img.h - h : 0;
        Image part;
        part.w = w; part.h = h;
        part.rgb.resize(size_t(w) * h * 3);
        for (int y = 0; y < h; y++)
            std::copy_n(&img.rgb[(size_t(y0 + y) * img.w + x0) * 3], size_t(w) * 3, &part.rgb[size_t(y) * w * 3]);
        n += run(part, min_conf);
    }
    return n;
}

FaceEmbedder::FaceEmbedder(const std::string& dir, const std::string& device, const std::string& cache)
    : landmarks_(std::make_unique<Net>(dir + platform::native("/landmarks-regression-retail-0009.xml"), device, cache)),
      reid_(std::make_unique<Net>(dir + platform::native("/face-reidentification-retail-0095.xml"), device, cache)) {}

// a w x h picture sampled from `src` through an affine map: source = (m0*x + m1*y + m2, m3*x + m4*y + m5), bilinear;
// black outside the picture
static Image warp(const Image& src, int w, int h, const double m[6]) {
    Image out;
    out.w = w; out.h = h;
    out.rgb.assign(size_t(w) * h * 3, 0);
    if (src.w < 2 || src.h < 2) return out;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const double sx = m[0] * x + m[1] * y + m[2], sy = m[3] * x + m[4] * y + m[5];
            if (sx < 0 || sy < 0 || sx > src.w - 1 || sy > src.h - 1) continue;
            const int x0 = std::min(int(sx), src.w - 2), y0 = std::min(int(sy), src.h - 2);
            const double fx = sx - x0, fy = sy - y0;
            const uint8_t* p00 = &src.rgb[(size_t(y0) * src.w + x0) * 3];
            const uint8_t* p10 = p00 + 3;
            const uint8_t* p01 = p00 + size_t(src.w) * 3;
            const uint8_t* p11 = p01 + 3;
            for (int c = 0; c < 3; c++) {
                const double v = (p00[c] * (1 - fx) + p10[c] * fx) * (1 - fy) + (p01[c] * (1 - fx) + p11[c] * fx) * fy;
                out.rgb[(size_t(y) * w + x) * 3 + size_t(c)] = uint8_t(std::clamp(v + 0.5, 0.0, 255.0));
            }
        }
    return out;
}

bool FaceEmbedder::embed(const Image& img, const FaceBox& box, std::vector<float>& out, Image* aligned, std::string* why) {
    auto no = [&](const char* w) { if (why) *why = w; return false; };
    // the box, a little larger (as the landmarks network was trained), in pixels
    const double bw = (box.x1 - box.x0) * img.w, bh = (box.y1 - box.y0) * img.h;
    if (std::min(bw, bh) < 40) return no("smaller than 40 pixels");
    const double cx = (box.x0 + box.x1) / 2 * img.w, cy = (box.y0 + box.y1) / 2 * img.h, rw = bw * 1.15, rh = bh * 1.15;
    // 1. the landmarks, from the box at 48 x 48
    const int L = 48;
    const double crop[6] = {rw / L, 0, cx - rw / 2, 0, rh / L, cy - rh / 2};
    const std::vector<float> lp = bgr_planes(warp(img, L, L, crop));
    const auto lo = landmarks_->run({Tensor{Tensor::F32, {1, 3, L, L}, lp.data()}}).at(0);
    if (lo.size() < 10) return no("no landmarks");
    double px[5], py[5];                                           // eyes, nose, mouth corners, in the picture
    for (int i = 0; i < 5; i++) { px[i] = cx - rw / 2 + lo[size_t(2 * i)] * rw; py[i] = cy - rh / 2 + lo[size_t(2 * i + 1)] * rh; }
    // a face turned away: the eyes close together for the face's width
    if (std::hypot(px[1] - px[0], py[1] - py[0]) < 0.22 * rw) return no("turned away");
    // 2. the similarity (turn, scale, shift) that puts the five points where they sit on a face looking straight ahead
    static const double ref[5][2] = {{30.2946 / 96, 51.6963 / 112}, {65.5318 / 96, 51.5014 / 112}, {48.0252 / 96, 71.7366 / 112},
                                      {33.5493 / 96, 92.3655 / 112}, {62.7299 / 96, 92.2041 / 112}};
    double msx = 0, msy = 0, mdx = 0, mdy = 0;
    for (int i = 0; i < 5; i++) { msx += px[i] / 5; msy += py[i] / 5; mdx += ref[i][0] * kSize / 5; mdy += ref[i][1] * kSize / 5; }
    double sa = 0, sb = 0, ss = 0;                                 // face = [a -b; b a] (picture - ms) + md
    for (int i = 0; i < 5; i++) {
        const double xs = px[i] - msx, ys = py[i] - msy, xd = ref[i][0] * kSize - mdx, yd = ref[i][1] * kSize - mdy;
        sa += xs * xd + ys * yd; sb += xs * yd - ys * xd; ss += xs * xs + ys * ys;
    }
    if (ss <= 0) return no("landmarks on one point");
    const double a = sa / ss, b = sb / ss, k = a * a + b * b;
    // its inverse, from the face to the picture: picture = 1/k [a b; -b a] (face - md) + ms
    const double ia = a / k, ib = b / k;
    const double m[6] = {ia, ib, msx - ia * mdx - ib * mdy, -ib, ia, msy + ib * mdx - ia * mdy};
    Image face = warp(img, kSize, kSize, m);
    // 3. who it is
    const std::vector<float> fp = bgr_planes(face);
    auto e = reid_->run({Tensor{Tensor::F32, {1, 3, kSize, kSize}, fp.data()}}).at(0);
    if (e.size() != size_t(kDim)) return no("unexpected output");
    double n = 0;
    for (float v : e) n += double(v) * v;
    n = std::sqrt(n);
    if (n <= 0) return no("empty description");
    for (auto& v : e) v = float(v / n);
    out = std::move(e);
    if (aligned) *aligned = std::move(face);
    return true;
}

std::string find_models(const std::string& data_dir) {
    if (const char* e = std::getenv("KAIROPHOTO_MODELS")) if (*e && platform::exists(std::string(e) + platform::native("/clip/image.xml"))) return e;
    for (const std::string& d : {platform::exe_dir() + platform::native("/models"), data_dir + platform::native("/models")}) if (platform::exists(d + platform::native("/clip/image.xml"))) return d;
    return "";
}

}  // namespace kp::ai
