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
    std::call_once(image_once_, [&] { image_ = std::make_unique<Net>(dir_ + "\\image.xml", device_, cache_); });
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
        tok_ = std::make_unique<Tokenizer>(dir_ + "\\vocab.txt");
        text_ = std::make_unique<Net>(dir_ + "\\text.xml", device_, cache_);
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

Faces FaceDetector::detect(const Image& img, float min_conf) {
    // 300 x 300, stretched; planes B, G, R; 0..255
    const int S = 300;
    const Image r = resize_exact(img, S, S);
    std::vector<float> px(size_t(3) * S * S);
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++)
            for (int c = 0; c < 3; c++) px[size_t(c) * S * S + size_t(y) * S + x] = r.rgb[(size_t(y) * S + x) * 3 + (2 - c)];
    auto out = net_->run({Tensor{Tensor::F32, {1, 3, S, S}, px.data()}});
    Faces f;
    const auto& d = out.at(0);                                     // 200 x [image, label, confidence, x0, y0, x1, y1]
    for (size_t i = 0; i + 7 <= d.size(); i += 7) {
        if (d[i] < 0) break;                                       // the list ends with -1
        if (d[i + 2] < min_conf) continue;
        const double a = std::max(0.0, double(d[i + 5] - d[i + 3])) * std::max(0.0, double(d[i + 6] - d[i + 4]));
        if (a <= 0) continue;
        f.count++;
        f.largest = std::max(f.largest, a);
    }
    return f;
}

std::string find_models(const std::string& data_dir) {
    if (const char* e = std::getenv("KAIROPHOTO_MODELS")) if (*e && platform::exists(std::string(e) + "\\clip\\image.xml")) return e;
    for (const std::string& d : {platform::exe_dir() + "\\models", data_dir + "\\models"}) if (platform::exists(d + "\\clip\\image.xml")) return d;
    return "";
}

}  // namespace kp::ai
