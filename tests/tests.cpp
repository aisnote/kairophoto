// tests.cpp — kairophoto's checks: pictures made here (JPEG through TurboJPEG, PNG through libpng), scanned into a
// catalogue in a temporary folder, grouped, moved to the trash and back.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <png.h>
#include <random>
#include <turbojpeg.h>
#include <cmath>
#include <thread>
#include "ai/vision.hpp"
#include "core/features.hpp"
#include "core/image.hpp"
#include "core/library.hpp"
#include "core/places.hpp"
#include "core/scan.hpp"
#include "platform/platform.hpp"

using namespace kp;
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

// a picture with structure: gradients and a few shapes, so that it has edges and a distinctive hash
static Image make_picture(int w, int h, int seed, int dark = 0) {
    Image im;
    im.w = w; im.h = h;
    im.rgb.resize(size_t(w) * h * 3);
    std::mt19937 rng{static_cast<unsigned>(seed)};
    struct Box { int x, y, s; uint8_t c[3]; };
    std::vector<Box> boxes;
    for (int i = 0; i < 12; i++) boxes.push_back({int(rng() % unsigned(w)), int(rng() % unsigned(h)), int(20 + rng() % unsigned(w / 4)), {uint8_t(rng()), uint8_t(rng()), uint8_t(rng())}});
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t* p = &im.rgb[(size_t(y) * w + x) * 3];
            p[0] = uint8_t(x * 255 / w); p[1] = uint8_t(y * 255 / h); p[2] = uint8_t((x + y) * 127 / (w + h));
            for (auto& b : boxes) if (std::abs(x - b.x) < b.s && std::abs(y - b.y) < b.s / 2) std::memcpy(p, b.c, 3);
            if (dark) for (int c = 0; c < 3; c++) p[c] = uint8_t(p[c] / dark);
        }
    return im;
}
static void write_jpeg(const std::string& path, const Image& im, int quality) {
    tjhandle tj = tjInitCompress();
    unsigned char* buf = nullptr;
    unsigned long n = 0;
    tjCompress2(tj, im.rgb.data(), im.w, 0, im.h, TJPF_RGB, &buf, &n, TJSAMP_420, quality, 0);
    FILE* f = std::fopen(path.c_str(), "wb");
    std::fwrite(buf, 1, n, f);
    std::fclose(f);
    tjFree(buf);
    tjDestroy(tj);
}
static void write_png(const std::string& path, const Image& im) {
    png_image p;
    std::memset(&p, 0, sizeof p);
    p.version = PNG_IMAGE_VERSION; p.width = unsigned(im.w); p.height = unsigned(im.h); p.format = PNG_FORMAT_RGB;
    png_image_write_to_file(&p, path.c_str(), 0, im.rgb.data(), 0, nullptr);
}

// --bench N: a catalogue of N made-up files (a tenth of them near copies of another, some bursts), and how long the
// catalogue's operations take on it
static int bench(int n) {
    const std::string dir = (fs::temp_directory_path() / ("kp_bench_" + platform::random_token(4))).string();
    using Clk = std::chrono::steady_clock;
    auto ms = [](Clk::time_point t) { return std::chrono::duration<double, std::milli>(Clk::now() - t).count(); };
    std::mt19937_64 rng(42);
    {
        Library lib(dir);
        const int64_t root = lib.root_id(dir);
        auto t = Clk::now();
        std::vector<FileInfo> batch;
        int64_t when = 1700000000;
        uint64_t last_hash = 0;
        for (int i = 0; i < n; i++) {
            FileInfo f;
            f.root_id = root;
            f.rel = platform::native("2024/") + std::to_string(i / 500) + platform::native("/IMG_") + std::to_string(i) + ".heic";
            f.path = dir + platform::native("/") + f.rel;
            f.ext = "heic"; f.kind = i % 20 == 0 ? "video" : "photo";
            f.size = 1000000 + rng() % 4000000; f.mtime = when * 1000;
            f.hash = platform::random_token(16);
            f.width = 4032; f.height = 3024;
            when += (rng() % 10 == 0) ? 2 : 600;                                  // bursts now and then
            f.taken = when; f.taken_text = "2024-01-01 00:00:00";
            const bool near = rng() % 10 == 0 && last_hash;
            f.phash = near ? last_hash ^ (1ull << (rng() % 64)) ^ (1ull << (rng() % 64)) : rng();
            f.dhash = f.phash;
            last_hash = f.phash;
            f.sharpness = 500 + double(rng() % 3000); f.brightness = 120;
            f.flags = (rng() % 50 == 0) ? kScreenshot : 0;
            f.category = f.flags ? "screenshot" : f.kind;
            f.thumb = f.hash;
            batch.push_back(f);
            if (batch.size() == 2000) { lib.save(batch); batch.clear(); }
        }
        lib.save(batch);
        std::printf("save %d rows      %8.0f ms\n", n, ms(t));
        t = Clk::now(); auto k = lib.known(root); std::printf("known (index)      %8.0f ms (%zu)\n", ms(t), k.size());
        t = Clk::now(); int g = lib.regroup(); std::printf("regroup            %8.0f ms (%d groups)\n", ms(t), g);
        t = Clk::now(); g = lib.regroup(); std::printf("regroup again      %8.0f ms (nothing changed)\n", ms(t));
        t = Clk::now(); auto st = lib.stats(); std::printf("stats              %8.0f ms\n", ms(t));
        t = Clk::now(); auto q = lib.query(json::Value::object({{"limit", int64_t(300)}})); std::printf("query, first page  %8.0f ms (total %lld)\n", ms(t), (long long)q["total"].integer());
        t = Clk::now(); q = lib.query(json::Value::object({{"limit", int64_t(300)}, {"offset", int64_t(n / 2)}})); std::printf("query, middle page %8.0f ms\n", ms(t));
        t = Clk::now(); q = lib.query(json::Value::object({{"suggest", true}, {"limit", int64_t(300)}})); std::printf("query, suggested   %8.0f ms (total %lld)\n", ms(t), (long long)q["total"].integer());
        t = Clk::now(); q = lib.query(json::Value::object({{"q", "IMG_9999"}, {"limit", int64_t(300)}})); std::printf("query, text        %8.0f ms\n", ms(t));
        t = Clk::now(); auto gr = lib.groups("similar", 40, 0); std::printf("groups, first page %8.0f ms (%lld groups)\n", ms(t), (long long)gr["groups"].integer());
        // faces: a third of the files with one, of n/30 people (a person's faces about 0.65 from their mean, as measured)
        {
            const int people = std::max(1, n / 30);
            std::normal_distribution<float> g(0.f, 1.f);
            auto unit = [](std::vector<float> v) { double s = 0; for (float x : v) s += double(x) * x; for (auto& x : v) x = float(x / std::sqrt(s)); return v; };
            std::vector<std::vector<float>> centre(static_cast<size_t>(people));
            for (auto& c : centre) { c.resize(256); for (auto& x : c) x = g(rng); c = unit(c); }
            std::vector<FaceSave> fs;
            for (int i = 1; i <= n; i += 3) {
                std::vector<float> v(256);
                const auto& c = centre[rng() % size_t(people)];
                for (size_t k = 0; k < 256; k++) v[k] = c[k] * 1.15f + g(rng) / 16.f;
                fs.push_back(FaceSave{i, {FaceRow{0.4f, 0.3f, 0.2f, 0.25f, 0.9f, pack(unit(v)), ""}}});
            }
            t = Clk::now(); lib.save_faces(fs); std::printf("save %zu faces    %8.0f ms\n", fs.size(), ms(t));
            t = Clk::now(); int p = lib.cluster_faces(); std::printf("cluster faces      %8.0f ms (%d persons of %d)\n", ms(t), p, people);
            t = Clk::now(); p = lib.cluster_faces(); std::printf("cluster again      %8.0f ms (nothing new)\n", ms(t));
            t = Clk::now(); auto ps = lib.persons(2, false); std::printf("persons            %8.0f ms\n", ms(t));
            t = Clk::now(); st = lib.stats(); std::printf("stats with faces   %8.0f ms\n", ms(t));
        }
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    return 0;
}

// --clip <models> [device]: the C++ tokenizer and encoders against the references written by tools/export_models.py,
// then how fast the image encoder and the face detector run (device CPU by default; CUDA: the GPU)
static int clip_check(const std::string& models, const std::string& device) {
    std::string text, err;
    if (!platform::read_file(models + platform::native("/clip/reference.json"), text, err)) { std::printf("%s\n", err.c_str()); return 1; }
    const json::Value ref = json::Value::parse(text);
    ai::Tokenizer tok(models + platform::native("/clip/vocab.txt"));
    ai::Clip clip(models + platform::native("/clip"), device, "");
    std::printf("runtime %s, device %s\n", ai::runtime_version().c_str(), device.c_str());
    auto cosine = [](const std::vector<float>& a, const json::Value& b) {
        double d = 0, na = 0, nb = 0;
        for (size_t i = 0; i < a.size(); i++) { const double y = b[i].num(); d += a[i] * y; na += double(a[i]) * a[i]; nb += y * y; }
        return d / std::sqrt(na * nb);
    };
    for (size_t t = 0; t < ref["texts"].size(); t++) {
        std::vector<int64_t> ids, mask;
        tok.encode(ref["texts"][t].str(), 52, ids, mask);
        bool same = true;
        for (size_t i = 0; i < 52; i++) same = same && ids[i] == ref["text_ids"][t][i].integer();
        CHECK(same);
        const double c = cosine(clip.text(ref["texts"][t].str()), ref["text"][t]);
        std::printf("text \"%s\": tokens %s, cosine %.5f\n", ref["texts"][t].str().c_str(), same ? "same" : "DIFFER", c);
        CHECK(c > 0.999);
    }
    std::string png;
    platform::read_file(models + platform::native("/clip/reference.png"), png, err);
    Image img;
    decode_png(png, img, err);
    const double c = cosine(clip.image(img), ref["image"]);
    std::printf("image: cosine %.5f\n", c);
    CHECK(c > 0.98);
    using Clk = std::chrono::steady_clock;
    ai::FaceDetector fd(models + platform::native("/face/face-detection-retail-0004.xml"), device, "");
    fd.detect(img);                                                  // both compiled (warmed) before timing
    for (int i = 0; i < 8; i++) clip.image(img);
    const int hw = int(std::max(1u, std::thread::hardware_concurrency()));
    for (int threads : {1, 4, 12, hw, 2 * hw}) {
        // as many pictures as each thread does in about 3 s
        std::atomic<int64_t> n{0};
        const auto t0 = Clk::now(), stop = t0 + std::chrono::seconds(3);
        std::vector<std::thread> pool;
        for (int k = 0; k < threads; k++) pool.emplace_back([&] { while (Clk::now() < stop) { clip.image(img); n++; } });
        for (auto& t : pool) t.join();
        const double s = std::chrono::duration<double>(Clk::now() - t0).count();
        std::printf("image encoder, %2d threads: %.1f pictures a second\n", threads, double(n) / s);
    }
    {
        auto t0 = Clk::now();
        std::vector<std::thread> pool;
        for (int k = 0; k < 12; k++) pool.emplace_back([&] { for (int i = 0; i < 20; i++) fd.detect(img); });
        for (auto& t : pool) t.join();
        std::printf("face detector, 12 threads: %.0f pictures a second\n", 240 / std::chrono::duration<double>(Clk::now() - t0).count());
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--bench") return bench(std::atoi(argv[2]));
    if ((argc == 3 || argc == 4) && std::string(argv[1]) == "--clip") return clip_check(argv[2], argc == 4 ? argv[3] : "CPU");
    // features: a picture and its re-encoded, slightly shrunk copy hash alike; another picture does not
    {
        Image a = make_picture(800, 600, 1), b = resize_fit(a, 700), c = make_picture(800, 600, 2);
        const Features fa = compute_features(a), fb = compute_features(b), fc = compute_features(c);
        CHECK(hamming(fa.phash, fb.phash) <= 4);
        CHECK(hamming(fa.phash, fc.phash) > 12);
        Image blurred = a;                                               // a 9 x 9 box blur
        for (int y = 0; y < a.h; y++)
            for (int x = 0; x < a.w; x++)
                for (int c = 0; c < 3; c++) {
                    int s = 0, n = 0;
                    for (int dy = -4; dy <= 4; dy++) for (int dx = -4; dx <= 4; dx++) {
                        const int yy = y + dy, xx = x + dx;
                        if (yy >= 0 && yy < a.h && xx >= 0 && xx < a.w) { s += a.rgb[(size_t(yy) * a.w + xx) * 3 + c]; n++; }
                    }
                    blurred.rgb[(size_t(y) * a.w + x) * 3 + c] = uint8_t(s / n);
                }
        const Features fbl = compute_features(blurred);
        CHECK(fa.sharpness > fbl.sharpness * 3);
        Image o = orient(a, 6);
        CHECK(o.w == 600 && o.h == 800);
        CHECK(std::memcmp(&o.rgb[(0 * 600 + 599) * 3], &a.rgb[0], 3) == 0);   // turned 90 clockwise: the top-left corner goes top-right
    }
    // place names: a US place with its state (in Chinese), elsewhere town and country as before
    {
        Place us; us.name = "Pismo Beach"; us.zh = "皮斯摩海滩"; us.state = "California"; us.cc = "US"; us.country = "United States"; us.country_zh = "美国";
        CHECK(us.label() == "皮斯摩海滩 · 加利福尼亚州 · 美国");
        CHECK(us.label_en() == "Pismo Beach, California, United States");
        Place cn; cn.name = "Hangzhou"; cn.zh = "杭州"; cn.state = "Zhejiang"; cn.cc = "CN"; cn.country = "China"; cn.country_zh = "中国";
        CHECK(cn.label() == "杭州 · 中国");
        Place dc; dc.name = "Washington"; dc.zh = "华盛顿"; dc.state = "District of Columbia"; dc.cc = "US"; dc.country_zh = "美国";
        CHECK(dc.label() == "华盛顿 · 华盛顿特区 · 美国");
    }
    const std::string dir = (fs::temp_directory_path() / ("kp_test_" + platform::random_token(4))).string();
    const std::string photos = dir + platform::native("/photos"), data = dir + platform::native("/data"), trash = dir + platform::native("/trash");
    fs::create_directories(photos + platform::native("/sub"));
    Image base = make_picture(1600, 1200, 7);
    write_jpeg(photos + platform::native("/a.jpg"), base, 92);
    fs::copy_file(photos + platform::native("/a.jpg"), photos + platform::native("/sub/a copy.jpg"));                    // an exact copy
    write_jpeg(photos + platform::native("/a_resaved.jpg"), resize_fit(base, 1500), 80);                 // nearly the same
    write_jpeg(photos + platform::native("/other.jpg"), make_picture(1600, 1200, 9), 90);
    write_png(photos + platform::native("/Screen.png"), make_picture(1170, 2532, 3));                    // a phone screen's size, no camera
    write_jpeg(photos + platform::native("/b.jpg"), make_picture(1600, 1200, 21), 90);
    fs::copy_file(photos + platform::native("/b.jpg"), photos + platform::native("/sub/b copy.jpg"));                    // an exact copy, nothing else like it
    write_jpeg(photos + platform::native("/pocket.jpg"), resize_fit(make_picture(1600, 1200, 11, 12), 40), 90);   // dark and smeared, tiny
    {
        Library lib(data);
        lib.set_setting("trash_dir", trash);
        ScanOptions o;
        o.roots = {photos};
        ScanReport r = scan(lib, o, nullptr);
        CHECK(r.listed == 8);
        CHECK(r.analysed == 8);
        CHECK(r.errors == 0);
        for (auto& e : r.error_samples) std::printf("  error: %s: %s\n", e.first.c_str(), e.second.c_str());
        auto all = lib.query(json::Value::object({{"sort", "path"}}));
        CHECK(all["total"].integer() == 8);
        auto shots = lib.query(json::Value::object({{"category", "screenshot"}}));
        CHECK(shots["total"].integer() == 1);
        auto exact = lib.groups("exact", 10, 0);
        CHECK(exact["groups"].integer() == 1);
        auto similar = lib.groups("similar", 10, 0);
        CHECK(similar["groups"].integer() == 1);                                       // a.jpg, its copy and the resaved one together
        CHECK(similar["list"].size() == 1 && similar["list"][size_t(0)]["count"].integer() == 3);
        auto sug = lib.query(json::Value::object({{"suggest", true}}));
        CHECK(sug["total"].integer() >= 2);
        // a second scan finds nothing to do
        ScanReport r2 = scan(lib, o, nullptr);
        CHECK(r2.unchanged == 8 && r2.analysed == 0);
        // trash and back
        int64_t id = 0;
        for (auto& f : all["files"].items()) if (f["rel"].str() == platform::native("sub/a copy.jpg")) id = f["id"].integer();
        CHECK(id != 0);
        auto t = lib.trash({id}, false);
        CHECK(t[size_t(0)]["ok"].boolean());
        CHECK(!platform::exists(photos + platform::native("/sub/a copy.jpg")));
        CHECK(platform::exists(trash + platform::native("/photos/sub/a copy.jpg")));
        CHECK(lib.query(json::Value::object())["total"].integer() == 7);
        ScanReport r3 = scan(lib, o, nullptr);                                         // the trashed file is not "gone"
        CHECK(r3.missing == 0);
        auto b = lib.restore({id}, false);
        CHECK(b[size_t(0)]["ok"].boolean());
        CHECK(platform::exists(photos + platform::native("/sub/a copy.jpg")));
        CHECK(lib.query(json::Value::object())["total"].integer() == 8);
        // a file removed by hand is "missing" after the next scan
        fs::remove(photos + platform::native("/other.jpg"));
        ScanReport r4 = scan(lib, o, nullptr);
        CHECK(r4.missing == 1);

        // one click for the extra exact copies: only what is truly a second copy moves
        write_jpeg(photos + platform::native("/c.jpg"), make_picture(1600, 1200, 31), 90);
        fs::create_hard_link(photos + platform::native("/c.jpg"), photos + platform::native("/sub/c link.jpg"));            // one file, two paths: not a copy
        scan(lib, o, nullptr);
        auto plan = lib.trash_copies(true, 0, 0);
        CHECK(plan["groups"].integer() == 3);                                             // a (inside a similar group), b, c
        CHECK(plan["files"].integer() == 3);
        {
            // b's copy changes after the scan, its size kept: the catalogue still thinks it a copy
            std::string bytes, err;
            platform::read_file(photos + platform::native("/sub/b copy.jpg"), bytes, err);
            bytes[bytes.size() / 2] ^= 0x55;
            platform::write_file_atomic(photos + platform::native("/sub/b copy.jpg"), bytes.data(), bytes.size(), err);
        }
        auto tc = lib.trash_copies(false, 0, 60000);
        CHECK(tc["checked"].integer() == 3);
        CHECK(tc["moved"].integer() == 1);
        CHECK(tc["next"].integer() == 0);
        CHECK(tc["skipped"].size() == 2);
        for (auto& x : tc["skipped"].items()) std::printf("  left: %s (%s)\n", x["path"].str().c_str(), x["error"].str().c_str());
        CHECK(platform::exists(photos + platform::native("/a.jpg")) && !platform::exists(photos + platform::native("/sub/a copy.jpg")));
        CHECK(platform::exists(trash + platform::native("/photos/sub/a copy.jpg")));
        CHECK(platform::exists(photos + platform::native("/sub/b copy.jpg")) && platform::exists(photos + platform::native("/sub/c link.jpg")));
        CHECK(lib.trash_copies(true, 0, 0)["files"].integer() == 2);                     // the two left, nothing else

        // the original is the file written to the disk first, wherever it is: not the shorter path
        fs::create_directories(photos + platform::native("/sub/deep"));
        write_jpeg(photos + platform::native("/sub/deep/e original.jpg"), make_picture(1600, 1200, 41), 90);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        fs::copy_file(photos + platform::native("/sub/deep/e original.jpg"), photos + platform::native("/e.jpg"));   // later, shorter
        if (platform::created_ms(photos + platform::native("/e.jpg")) > platform::created_ms(photos + platform::native("/sub/deep/e original.jpg"))) {
            scan(lib, o, nullptr);
            const json::Value es = lib.query(json::Value::object({{"q", "e"}, {"limit", int64_t(100)}}));
            for (auto& f : es["files"].items())
                if (f["rel"].str() == platform::native("sub/deep/e original.jpg")) CHECK(f["best"].boolean());   // the page's "keep"
            auto te = lib.trash_copies(false, 0, 60000);
            CHECK(te["moved"].integer() == 1);
            CHECK(!platform::exists(photos + platform::native("/e.jpg")));
            CHECK(platform::exists(photos + platform::native("/sub/deep/e original.jpg")));
            const json::Value tr = lib.query(json::Value::object({{"status", "trashed"}, {"limit", int64_t(100)}}));
            for (auto& f : tr["files"].items())                                          // back: the trash tests below count on it
                if (f["rel"].str() == "e.jpg") CHECK(lib.restore({f["id"].integer()}, false)[size_t(0)]["ok"].boolean());
        } else {
            std::printf("  (this file system keeps no creation times: the original-first check is skipped)\n");
        }

        // emptying the trash: by default only copies of a file still kept, checked again
        int64_t pocket = 0, link = 0;
        const json::Value now = lib.query(json::Value::object({{"limit", int64_t(100)}}));
        for (auto& f : now["files"].items()) {
            if (f["rel"].str() == "pocket.jpg") pocket = f["id"].integer();
            if (f["rel"].str() == platform::native("sub/c link.jpg")) link = f["id"].integer();
        }
        CHECK(pocket && link);
        lib.trash({pocket, link}, false);                                                 // not copies of anything else kept
        auto et0 = lib.empty_trash(false, true, 0, 0);
        CHECK(et0["files"].integer() == 3);
        CHECK(et0["copies"].integer() == 2);                                              // a copy, and c link by its hash
        fs::rename(photos + platform::native("/a.jpg"), dir + platform::native("/a away.jpg"));                             // the kept one is gone: its copy stays
        auto et1 = lib.empty_trash(false, false, 0, 60000);
        CHECK(et1["deleted"].integer() == 0);
        CHECK(platform::exists(trash + platform::native("/photos/sub/a copy.jpg")));
        fs::rename(dir + platform::native("/a away.jpg"), photos + platform::native("/a.jpg"));
        auto et2 = lib.empty_trash(false, false, 0, 60000);
        CHECK(et2["deleted"].integer() == 1);
        CHECK(!platform::exists(trash + platform::native("/photos/sub/a copy.jpg")));
        CHECK(platform::exists(photos + platform::native("/a.jpg")));
        CHECK(platform::exists(trash + platform::native("/photos/pocket.jpg")) && platform::exists(trash + platform::native("/photos/sub/c link.jpg")));
        CHECK(lib.query(json::Value::object({{"status", "trashed"}}))["total"].integer() == 2);
        // --all: the rest too, and the folders left empty
        auto et3 = lib.empty_trash(true, false, 0, 60000);
        CHECK(et3["deleted"].integer() == 2);
        CHECK(lib.query(json::Value::object({{"status", "trashed"}}))["total"].integer() == 0);
        CHECK(platform::exists(photos + platform::native("/c.jpg")));
        int left = 0;
        platform::walk(trash, {}, [&](const platform::DirEntry&) { left++; }, [](const std::string&, const std::string&) {});
        CHECK(left == 0);
        CHECK(!platform::exists(trash + platform::native("/photos/sub")));
    }
    // A content scanned before, in another folder, is not looked at again: its analysis is taken
    {
        const std::string A = dir + platform::native("/A"), B = dir + platform::native("/B"), data2 = dir + platform::native("/data2");
        fs::create_directories(A); fs::create_directories(B);
        write_jpeg(A + platform::native("/one.jpg"), make_picture(1200, 900, 51), 90);
        write_jpeg(A + platform::native("/two.jpg"), make_picture(1200, 900, 52), 90);
        Library lib(data2);
        ScanOptions oa; oa.roots = {A};
        ScanReport ra = scan(lib, oa, nullptr);
        CHECK(ra.analysed == 2 && ra.reused == 0);
        fs::copy_file(A + platform::native("/one.jpg"), B + platform::native("/one again.jpg"));     // the same content, another folder
        write_jpeg(B + platform::native("/three.jpg"), make_picture(1200, 900, 53), 90);             // new
        ScanOptions ob; ob.roots = {B};
        ScanReport rb = scan(lib, ob, nullptr);
        CHECK(rb.analysed == 2);
        CHECK(rb.reused == 1);
        const json::Value all = lib.query(json::Value::object({{"sort", "path"}, {"limit", int64_t(10)}}));
        json::Value one, again;
        for (auto& f : all["files"].items()) {
            if (f["rel"].str() == "one.jpg") one = f;
            if (f["rel"].str() == "one again.jpg") again = f;
        }
        CHECK(again["width"].integer() == one["width"].integer() && again["thumb"].str() == one["thumb"].str());
        CHECK(again["category"].str() == one["category"].str() && again["status"].str() == "ok");
        CHECK(again.has("group") && again["group_kind"].str() == "exact");
        // the same file with only a new modification time: hashed, nothing decoded
        fs::last_write_time(A + platform::native("/two.jpg"), fs::last_write_time(A + platform::native("/two.jpg")) + std::chrono::hours(1));
        ScanReport rc = scan(lib, oa, nullptr);
        CHECK(rc.analysed == 1 && rc.reused == 1);
        // --force: everything looked at again
        oa.force = true;
        ScanReport rd = scan(lib, oa, nullptr);
        CHECK(rd.analysed == 2 && rd.reused == 0);
    }
    // where things went wrong: a damaged picture, a macOS "._" companion (not a picture), a file gone; the log
    {
        const std::string E = dir + platform::native("/E"), data3 = dir + platform::native("/data3");
        fs::create_directories(E);
        write_jpeg(E + platform::native("/fine.jpg"), make_picture(800, 600, 61), 90);
        write_jpeg(E + platform::native("/leaves.jpg"), make_picture(800, 600, 62), 90);
        { std::string junk(5000, '\x05'); std::string err; platform::write_file_atomic(E + platform::native("/broken.jpg"), junk.data(), junk.size(), err); }
        { std::string mac(4096, '\0'); std::string err; platform::write_file_atomic(E + platform::native("/._fine.jpg"), mac.data(), mac.size(), err); }
        Library lib(data3);
        ScanOptions o; o.roots = {E};
        ScanReport r = scan(lib, o, nullptr);
        CHECK(r.listed == 3 && r.appledouble == 1);                                          // "._fine.jpg" left out
        CHECK(r.errors == 1);
        fs::remove(E + platform::native("/leaves.jpg"));
        scan(lib, o, nullptr);
        const json::Value e = lib.errors(0, 3);
        CHECK(e["unreadable"]["count"].integer() == 1);
        const json::Value& g = e["unreadable"]["groups"][size_t(0)];
        CHECK(g["count"].integer() == 1 && g.has("explain") && g["examples"].size() == 1);
        std::printf("  errors: %s -> %s\n", g["cause"].str().c_str(), g["explain"].str().c_str());
        CHECK(g["cause"].str().find(':') != std::string::npos && g["cause"].str().find("broken") == std::string::npos);   // no path in the cause
        CHECK(e["missing"]["count"].integer() == 1);
        CHECK(e["log"]["count"].integer() >= 1);                                            // the scan wrote the damaged file down
        CHECK(e["log"]["recent"].size() >= 1 && e["log"]["recent"][size_t(0)]["step"].str() == "scan");
        CHECK(platform::exists(lib.log_path()));
        // a damaged file stays as it is until it changes; --retry-errors looks at it again
        ScanReport same = scan(lib, o, nullptr);
        CHECK(same.analysed == 0);
        o.retry_errors = true;
        ScanReport again = scan(lib, o, nullptr);
        CHECK(again.analysed == 1 && again.errors == 1 && again.retried == 1);
        // other decoders (a newer libheif, ffmpeg installed): tried again once without being asked
        o.retry_errors = false;
        for (auto& r : lib.roots()) lib.set_setting("readers:" + std::to_string(r.first), "older decoders");
        ScanReport newer = scan(lib, o, nullptr);
        CHECK(newer.retried == 1);
        CHECK(scan(lib, o, nullptr).retried == 0);
        CHECK(lib.setting("heic_gps_checked") == "1");
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
