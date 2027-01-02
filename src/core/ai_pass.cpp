// ai_pass.cpp — faces, zero-shot labels and CLIP embeddings for every catalogued file, from its thumbnail.
#include "core/ai_pass.hpp"
#include "core/features.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <webp/decode.h>
#include "ai/net.hpp"
#include "core/analyze.hpp"
#include "ai/vision.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;
using Clock = std::chrono::steady_clock;
static double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

// What a picture may show: each label is the sum of its prompts' shares of a softmax over all prompts (CLIP's scale 100).
// Chinese prompts: the model was trained on Chinese captions.
struct Label { const char* name; uint32_t flag; std::vector<const char*> prompts; double min; };
static const std::vector<Label>& labels() {
    static const std::vector<Label> l = {
        {"people", kPeople, {"一张人物照片", "几个人的合影", "一个人的照片", "孩子的照片"}, 0.5},
        {"landscape", kLandscape, {"一张风景照片", "山川湖海的自然风光", "城市的街景和建筑", "天空和云", "海边的风景"}, 0.5},
        {"document", kDocument, {"一份文件或纸张", "收据或发票", "书页上的文字", "白板或黑板上的字", "表格或说明书"}, 0.5},
        {"food", kFood, {"一张美食照片", "一盘菜", "饮料或甜点", "餐桌上的食物"}, 0.5},
        {"pet", kPet, {"一只猫", "一只狗", "宠物"}, 0.5},
        // labels that set nothing: they take the share of pictures that are none of the above (without them, a picture
        // that is like nothing in the list goes to "people": seen with drawings, yards, garages)
        {"screen", 0, {"手机屏幕截图", "电脑屏幕"}, 1.1},
        {"object", 0, {"一件物品的特写", "室内的家具和房间", "工具和零件", "车辆", "纸箱和包装"}, 1.1},
        {"art", 0, {"动漫或卡通插画", "动漫人物", "卡通人物", "一幅画", "贴纸或卡片上的图案"}, 1.1},
        {"place", 0, {"地面或路面", "院子和围栏", "车库的天花板", "一面墙"}, 1.1},
    };
    return l;
}

static size_t art_label() {
    for (size_t i = 0; i < labels().size(); i++) if (std::string(labels()[i].name) == "art") return i;
    return 0;
}

namespace {
struct Engine {
    std::unique_ptr<ai::Clip> clip;
    std::unique_ptr<ai::FaceDetector> faces;
    std::unique_ptr<ai::FaceEmbedder> embedder;     // when its models are there
    std::unique_ptr<ai::PersonDetector> persons;    // when its model is there (models/person)
    std::mutex persons_mu;                          // one picture at a time
    std::string models, device;
};
std::mutex g_engine_mu;
std::unique_ptr<Engine> g_engine;

// The device: the one asked (--device), else the catalogue's setting, else chosen here: NVIDIA graphics when this build
// and the models have it (the CPU, without a word, when it then cannot be used), else the CPU.
std::string device_of(Library& lib, const std::string& asked, bool* automatic = nullptr) {
    const std::string d = !asked.empty() ? asked : lib.setting("ai_device", "");
    if (automatic) *automatic = d.empty();
    if (!d.empty()) return d;
    const std::string models = ai::available() ? ai::find_models(lib.data()) : "";
    return ai::gpu_build() && !models.empty() && platform::exists(models + platform::native("/clip/image.onnx")) ? "CUDA" : "CPU";
}

Engine& engine(Library& lib, const std::string& device) {
    std::lock_guard<std::mutex> l(g_engine_mu);
    if (g_engine && g_engine->device == device) return *g_engine;
    if (!ai::available()) throw std::runtime_error("this build of kairophoto has no AI runtime (OpenVINO, ONNX Runtime)");
    const std::string models = ai::find_models(lib.data());
    if (models.empty()) throw std::runtime_error("no models: a models folder (clip, face) next to kairophoto, in the catalogue's folder, or $KAIROPHOTO_MODELS");
    auto e = std::make_unique<Engine>();
    const std::string cache = lib.data() + platform::native("/ovcache");
    platform::make_dirs(cache);
    e->clip = std::make_unique<ai::Clip>(models + platform::native("/clip"), device, cache);
    e->faces = std::make_unique<ai::FaceDetector>(models + platform::native("/face/face-detection-retail-0004.xml"), device, cache);
    if (platform::exists(models + platform::native("/face/face-reidentification-retail-0095.xml")) && platform::exists(models + platform::native("/face/landmarks-regression-retail-0009.xml")))
        e->embedder = std::make_unique<ai::FaceEmbedder>(models + platform::native("/face"), device, cache);
    if (platform::exists(models + platform::native("/person/person-detection-0202.xml")))
        e->persons = std::make_unique<ai::PersonDetector>(models + platform::native("/person/person-detection-0202.xml"), device, cache);
    e->models = models;
    e->device = device;
    g_engine = std::move(e);
    return *g_engine;
}

bool read_thumb(Library& lib, const std::string& key, Image& img, std::string& error) {
    std::string bytes;
    if (!platform::read_file(lib.thumb_path(key), bytes, error)) return false;
    int w = 0, h = 0;
    uint8_t* p = WebPDecodeRGB(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), &w, &h);
    if (!p) { error = "cannot decode the thumbnail"; return false; }
    img.w = w; img.h = h;
    img.rgb.assign(p, p + size_t(w) * h * 3);
    WebPFree(p);
    return true;
}
}  // namespace

// Who is in the photos with faces: each face found again in a larger picture (the original, decoded at about 1600 px),
// aligned and described, its 128 x 128 picture kept; then the faces are sorted into persons.
static void face_pass(Library& lib, Engine& eng, const AiOptions& opt, AiReport& rep, const std::function<void(const AiProgress&)>& progress) {
    if (!eng.embedder) return;
    const auto t0 = Clock::now();
    std::vector<FaceTodo> todo = lib.face_todo();
    rep.face_photos = int64_t(todo.size());
    if (todo.empty()) { rep.persons = lib.cluster_faces(); rep.face_seconds = since(t0); return; }
    const int threads = opt.threads > 0 ? opt.threads : int(std::max(1u, std::thread::hardware_concurrency()));
    const Tools tools = find_tools();                               // videos: their frames through ffmpeg
    std::mutex mu;
    std::vector<FaceSave> done;
    std::atomic<size_t> next{0};
    std::atomic<int64_t> finished{0}, found{0};
    auto worker = [&] {
        for (;;) {
            if (opt.stop && opt.stop->load()) break;
            const size_t k = next++;
            if (k >= todo.size()) break;
            const FaceTodo& t = todo[k];
            FaceSave fs{t.id, {}, {}};
            try {
                struct Found { ai::FaceBox b; std::vector<float> e; Image face; };
                std::vector<Found> found_here;
                auto look = [&](const Image& img) {
                    const auto boxes = eng.faces->boxes(img, 0.7f);
                    for (size_t i = 0; i < boxes.size() && i < 50; i++) {
                        Found f{boxes[i], {}, {}};
                        if (eng.embedder->embed(img, f.b, f.e, &f.face)) found_here.push_back(std::move(f));
                    }
                };
                std::string bytes, err;
                if (t.kind == "video") {
                    // three frames (a tenth, the middle, nine tenths in); a person seen in several is kept once, at
                    // their largest
                    int frames = 0;
                    if (tools.ffmpeg.empty()) fs.error = "ffmpeg not found: the faces in videos need it";
                    else
                        for (double at : t.duration > 3 ? std::vector<double>{0.1 * t.duration, 0.5 * t.duration, 0.9 * t.duration} : std::vector<double>{1.0}) {
                            Image frame;
                            if (video_frame(t.path, at, 1600, tools, frame, err)) { look(frame); frames++; }
                        }
                    if (!tools.ffmpeg.empty() && !frames) fs.error = "no frame of the video could be read: " + err;
                    std::stable_sort(found_here.begin(), found_here.end(), [](const Found& x, const Found& y) {
                        return double(x.b.x1 - x.b.x0) * (x.b.y1 - x.b.y0) * x.b.conf > double(y.b.x1 - y.b.x0) * (y.b.y1 - y.b.y0) * y.b.conf;
                    });
                    std::vector<Found> kept;
                    for (auto& f : found_here) {
                        bool seen = false;
                        for (auto& k : kept) {
                            double d = 0;
                            for (size_t j = 0; j < f.e.size(); j++) d += double(f.e[j]) * k.e[j];
                            if (d >= kSamePerson) { seen = true; break; }
                        }
                        if (!seen) kept.push_back(std::move(f));
                    }
                    found_here = std::move(kept);
                } else {
                    Decoded d;
                    if (is_photo_ext(t.ext)) {
                        if (platform::read_file(t.path, bytes, err) && decode_small(t.ext, bytes, 1600, d, err)) look(d.img);
                        else fs.error = "the original could not be read: " + err;
                    }
                }
                for (size_t i = 0; i < found_here.size(); i++) {
                    const Found& f = found_here[i];
                    FaceRow r{f.b.x0, f.b.y0, f.b.x1 - f.b.x0, f.b.y1 - f.b.y0, f.b.conf, pack(f.e), t.thumb + "_" + std::to_string(i)};
                    const std::string path = lib.face_path(r.crop), webp = encode_webp(f.face, 80.f);
                    platform::make_dirs(path.substr(0, path.find_last_of(platform::separator())));
                    std::string werr;
                    platform::write_file_atomic(path, webp.data(), webp.size(), werr);
                    fs.faces.push_back(std::move(r));
                }
            } catch (const std::exception& ex) { fs.error = ex.what(); }
            if (!fs.error.empty()) lib.log("faces", t.path, fs.error);
            found += int64_t(fs.faces.size());
            std::lock_guard<std::mutex> l(mu);
            done.push_back(std::move(fs));
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < threads; i++) pool.emplace_back(worker);
    AiProgress pr;
    pr.faces = true;
    pr.todo = rep.face_photos;
    auto last = Clock::now();
    for (bool more = true; more;) {
        more = finished < int64_t(todo.size()) && !(opt.stop && opt.stop->load());
        if (more) std::this_thread::sleep_for(std::chrono::milliseconds(200));
        else for (auto& t : pool) if (t.joinable()) t.join();
        std::vector<FaceSave> batch;
        { std::lock_guard<std::mutex> l(mu); batch.swap(done); }
        finished += int64_t(batch.size());
        lib.save_faces(batch);
        pr.done = finished; pr.seconds = since(t0);
        if (progress && (since(last) > 0.5 || !more)) { last = Clock::now(); progress(pr); }
        if (more && finished >= int64_t(todo.size())) more = false;
    }
    for (auto& t : pool) if (t.joinable()) t.join();
    rep.faces = found;
    rep.persons = lib.cluster_faces();
    rep.face_seconds = since(t0);
}

AiReport ai_status(Library& lib) {
    AiReport r;
    r.runtime = ai::runtime_version();
    r.device = device_of(lib, "", &r.automatic);
    r.models = ai::available() ? ai::find_models(lib.data()) : "";
    r.available = ai::available() && !r.models.empty();
    if (!ai::available()) r.why_not = "this build has no AI runtime (OpenVINO, ONNX Runtime)";
    else if (r.models.empty()) r.why_not = "no models folder (clip, face) next to kairophoto, in the catalogue's folder, or at $KAIROPHOTO_MODELS";
    return r;
}

std::vector<float> text_embedding(Library& lib, const std::string& text) { return engine(lib, device_of(lib, "")).clip->text(text); }

int shows_people(Library& lib, const std::string& path, const std::string& ext) {
    if (!ai::available()) return -2;
    Engine* e = nullptr;
    try { e = &engine(lib, device_of(lib, "")); } catch (...) { return -2; }
    if (!e->persons) return -2;
    std::string bytes, err;
    Decoded d;
    if (!platform::read_file(path, bytes, err) || !decode_small(ext, bytes, 1600, d, err)) return -1;
    std::lock_guard<std::mutex> l(e->persons_mu);
    return e->persons->count(d.img) > 0 ? 1 : 0;
}

// the share of each label (labels()) in what a picture shows
static std::vector<double> label_shares(Engine& e, const Image& img) {
    struct P { size_t label; std::vector<float> v; };
    static std::mutex mu;
    static std::vector<P> prompts;
    {
        std::lock_guard<std::mutex> l(mu);
        if (prompts.empty()) for (size_t i = 0; i < labels().size(); i++) for (const char* p : labels()[i].prompts) prompts.push_back({i, e.clip->text(p)});
    }
    const std::vector<float> v = e.clip->image(img);
    std::vector<double> logit, share(labels().size(), 0.0);
    double mx = -1e9, sum = 0;
    for (auto& p : prompts) {
        double d = 0;
        for (size_t j = 0; j < size_t(ai::kEmbedDim); j++) d += double(v[j]) * p.v[j];
        logit.push_back(100 * d);
        mx = std::max(mx, 100 * d);
    }
    for (auto& x : logit) { x = std::exp(x - mx); sum += x; }
    for (size_t i = 0; i < prompts.size(); i++) share[prompts[i].label] += logit[i] / sum;
    return share;
}

int part_without_people(Library& lib, const std::string& path, const std::string& ext, PhotoPart& best) {
    if (!ai::available()) return -2;
    Engine* e = nullptr;
    try { e = &engine(lib, device_of(lib, "")); } catch (...) { return -2; }
    if (!e->persons) return -2;
    std::string bytes, err;
    Decoded d;
    if (!platform::read_file(path, bytes, err) || !decode_small(ext, bytes, 1600, d, err)) return -1;
    const Image& img = d.img;
    const int W = img.w, H = img.h;
    if (W < 500 || H < 500) return 0;
    std::lock_guard<std::mutex> l(e->persons_mu);
    // everyone, unsure finds too, with room around them (an arm, a shadow, hair)
    std::vector<ai::FaceBox> people = e->persons->boxes(img, 0.18f);
    for (auto& f : e->faces->boxes(img, 0.3f)) people.push_back({f.x0 - (f.x1 - f.x0), f.y0 - (f.y1 - f.y0) * 0.5f, f.x1 + (f.x1 - f.x0), f.y1 + (f.y1 - f.y0) * 2, f.conf});
    for (auto& b : people) { const float mx = (b.x1 - b.x0) * 0.25f + 0.02f, my = (b.y1 - b.y0) * 0.12f + 0.02f; b.x0 -= mx; b.x1 += mx; b.y0 -= my; b.y1 += my; }
    // how much there is to see: the edges, summed from the corner
    std::vector<double> sum(size_t(W + 1) * (H + 1), 0.0);
    auto grey = [&](int x, int y) { const uint8_t* p = &img.rgb[(size_t(y) * W + x) * 3]; return 0.3 * p[0] + 0.59 * p[1] + 0.11 * p[2]; };
    for (int y = 0; y < H; y++) {
        double row = 0;
        for (int x = 0; x < W; x++) {
            if (x + 1 < W && y + 1 < H) row += std::min(60.0, std::fabs(grey(x + 1, y) - grey(x, y)) + std::fabs(grey(x, y + 1) - grey(x, y)));
            sum[size_t(y + 1) * (W + 1) + x + 1] = sum[size_t(y) * (W + 1) + x + 1] + row;
        }
    }
    struct Cut { int x, y, w, h; double v; };
    std::vector<Cut> cuts;
    const double aspect = 0.96, most = std::min(double(H), W / aspect);      // the film's cards
    for (double f : {1.0, 0.86, 0.74, 0.63, 0.54, 0.46, 0.39}) {
        const int h = int(most * f), w = int(h * aspect);
        if (h < 380 || w < 380) break;
        for (int yi = 0; yi <= 8; yi++) for (int xi = 0; xi <= 10; xi++) {
            const int x = (W - w) * xi / 10, y = (H - h) * yi / 8;
            bool free = true;
            for (auto& b : people) if (b.x0 * W < x + w && b.x1 * W > x && b.y0 * H < y + h && b.y1 * H > y) { free = false; break; }
            if (!free) continue;
            const double edges = (sum[size_t(y + h) * (W + 1) + x + w] - sum[size_t(y) * (W + 1) + x + w] - sum[size_t(y + h) * (W + 1) + x] + sum[size_t(y) * (W + 1) + x]) / (double(w) * h);
            cuts.push_back({x, y, w, h, std::pow(f, 1.1) * std::min(1.0, 0.25 + edges / 14)});
        }
    }
    std::stable_sort(cuts.begin(), cuts.end(), [](const Cut& a, const Cut& b) { return a.v > b.v; });
    std::vector<Cut> tried;
    best.worth = 0;
    for (auto& c : cuts) {
        if (tried.size() >= 5) break;
        bool same = false;                                   // much like one looked at already
        for (auto& t : tried) {
            const double iw = std::max(0, std::min(c.x + c.w, t.x + t.w) - std::max(c.x, t.x)), ih = std::max(0, std::min(c.y + c.h, t.y + t.h) - std::max(c.y, t.y));
            if (iw * ih > 0.55 * (double(c.w) * c.h + double(t.w) * t.h - iw * ih)) same = true;
        }
        if (same) continue;
        tried.push_back(c);
        const Image part = crop(img, c.x, c.y, c.w, c.h);
        if (compute_features(part).sharpness < kBlurryBelow) continue;             // what lay behind them, out of focus
        if (e->persons->count(part, 0.25f) > 0 || !e->faces->boxes(part, 0.35f).empty()) continue;
        const std::vector<double> s = label_shares(*e, part);
        auto share = [&](const char* n) { for (size_t i = 0; i < labels().size(); i++) if (std::string(labels()[i].name) == n) return s[i]; return 0.0; };
        if (share("document") >= 0.12 || share("screen") >= 0.12 || share("art") >= 0.3 || share("object") >= 0.45 || share("people") >= 0.3) continue;
        const double shows = share("landscape") + 0.7 * share("place") + 0.8 * share("food") + share("pet");
        if (shows < 0.35) continue;
        if (c.v * shows > best.worth) best = {double(c.x) / W, double(c.y) / H, double(c.w) / W, double(c.h) / H, c.v * shows};
    }
    return best.worth > 0 ? 1 : 0;
}

// device CUDA that fell back to the CPU: said so in the report
static void note_fallback(AiReport& rep) {
    rep.fallback = ai::gpu_fallback();
    if (rep.fallback.empty()) return;
    rep.device = "CPU";
    if (rep.automatic) rep.fallback.clear();                        // chosen here, not asked: nothing to warn about
}

AiReport ai_pass(Library& lib, const AiOptions& opt, const std::function<void(const AiProgress&)>& progress) {
    AiReport rep = ai_status(lib);
    const auto t0 = Clock::now();
    if (!rep.available) return rep;
    rep.device = device_of(lib, opt.device, &rep.automatic);
    std::vector<AiTodo> todo = lib.ai_todo();
    rep.todo = int64_t(todo.size());
    Engine& eng = engine(lib, rep.device);
    rep.faces_available = eng.embedder != nullptr;
    if (todo.empty()) { face_pass(lib, eng, opt, rep, progress); note_fallback(rep); return rep; }
    // the prompts' embeddings, once
    struct P { size_t label; std::vector<float> e; };
    std::vector<P> prompts;
    for (size_t i = 0; i < labels().size(); i++) for (const char* p : labels()[i].prompts) prompts.push_back({i, eng.clip->text(p)});
    rep.load_seconds = since(t0);

    const int threads = opt.threads > 0 ? opt.threads : int(std::max(1u, std::thread::hardware_concurrency()));
    std::mutex mu;
    std::deque<AiInfo> done;
    std::atomic<size_t> next{0};
    std::atomic<int> running{threads};
    auto worker = [&] {
        for (;;) {
            if (opt.stop && opt.stop->load()) break;
            const size_t k = next++;
            if (k >= todo.size()) break;
            const AiTodo& t = todo[k];
            AiInfo a;
            a.id = t.id;
            a.flags = t.flags & ~kAiFlags;
            try {
                Image img;
                std::string err;
                if (!read_thumb(lib, t.thumb, img, err)) throw std::runtime_error(err);
                const ai::Faces f = eng.faces->detect(img);
                a.faces = f.count;
                a.face_area = f.largest;
                const std::vector<float> e = eng.clip->image(img);
                a.embedding = pack(e);
                // softmax over the prompts, summed per label
                std::vector<double> logit(prompts.size()), share(labels().size(), 0.0);
                double mx = -1e9, sum = 0;
                for (size_t i = 0; i < prompts.size(); i++) {
                    double d = 0;
                    for (int j = 0; j < ai::kEmbedDim; j++) d += double(e[size_t(j)]) * prompts[i].e[size_t(j)];
                    logit[i] = 100.0 * d;
                    mx = std::max(mx, logit[i]);
                }
                for (auto& x : logit) { x = std::exp(x - mx); sum += x; }
                for (size_t i = 0; i < prompts.size(); i++) share[prompts[i].label] += logit[i] / sum;
                Value lj = Value::object();
                for (size_t i = 0; i < labels().size(); i++) {
                    char b[16];
                    snprintf(b, sizeof b, "%.3f", share[i]);
                    lj.set(labels()[i].name, std::atof(b));
                    if (labels()[i].flag && share[i] >= labels()[i].min) a.flags |= labels()[i].flag;
                }
                // people: a face that CLIP does not contradict (the detector also finds faces in machinery and drawings),
                // or CLIP alone (people seen from behind or afar)
                if (f.count > 0 && f.largest >= 0.002 && share[0] >= 0.2) a.flags |= kPeople;
                // never a drawn or animated person (the detector finds their faces too)
                if (share[art_label()] >= share[0]) a.flags &= ~kPeople;
                a.labels = lj.dump();
            } catch (const std::exception& ex) {
                a.error = ex.what();
                a.labels = "{}";
                lib.log("ai", "#" + std::to_string(t.id), a.error);
            }
            a.category = category_of(a.flags, t.kind);
            std::lock_guard<std::mutex> l(mu);
            done.push_back(std::move(a));
        }
        running--;
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < threads; i++) pool.emplace_back(worker);
    AiProgress pr;
    pr.todo = rep.todo;
    auto last = Clock::now();
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        std::vector<AiInfo> batch;
        {
            std::lock_guard<std::mutex> l(mu);
            while (!done.empty()) { batch.push_back(std::move(done.front())); done.pop_front(); }
        }
        for (auto& a : batch) { rep.done++; if (!a.error.empty()) rep.errors++; }
        lib.save_ai(batch);
        pr.done = rep.done; pr.errors = rep.errors; pr.seconds = since(t0);
        if (progress && since(last) > 0.5) { last = Clock::now(); progress(pr); }
        if (running == 0) {
            std::lock_guard<std::mutex> l(mu);
            if (done.empty()) break;
        }
    }
    for (auto& t : pool) t.join();
    rep.stopped = opt.stop && opt.stop->load() && rep.done < rep.todo;
    if (!rep.stopped) face_pass(lib, eng, opt, rep, progress);
    rep.groups = lib.regroup();
    rep.seconds = since(t0);
    if (progress) { pr.seconds = rep.seconds; progress(pr); }
    note_fallback(rep);
    return rep;
}

}  // namespace kp
