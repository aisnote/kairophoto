// net_onnxruntime.cpp — NVIDIA graphics: a model run by ONNX Runtime's CUDA provider. The callers are many threads with
// one picture each; what they ask at about the same time is run as one batch (a GPU is fast only on many at once).
#include <onnxruntime_cxx_api.h>
#include <atomic>
#include <cctype>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include "ai/backend.hpp"
#include "platform/platform.hpp"

namespace kp::ai::backend::onnxruntime {

// At exit the models (kept in globals) would be freed after the CUDA provider has torn down its own state: freeing a
// session then crashes. The hook, registered after those globals were made, runs before they are freed and marks the
// exit; a session freed during it is left to the system, as is the environment.
static std::atomic<bool> g_exiting{false};
static Ort::Env& env() {
    static Ort::Env* e = [] {
        std::atexit([] { g_exiting = true; });
        // its own log quiet: its errors come back as exceptions, said once in plain words (explain); a missing GPU
        // would otherwise print a line for every model
        return new Ort::Env(ORT_LOGGING_LEVEL_FATAL, "kairophoto");
    }();
    return *e;
}

bool available() { return true; }
std::string version() { return Ort::GetVersionString(); }
bool takes(const std::string& device) { return device == "CUDA" || device.rfind("CUDA:", 0) == 0; }

// ONNX Runtime's message when CUDA cannot be used, in plain words (the usual causes on a machine without the GPU set up)
static std::string explain(const std::string& what) {
    std::string lib;                                                 // the first libsomething.so[.N] it names, ORT's aside
    for (size_t i = what.find("lib"); i != std::string::npos && lib.empty(); i = what.find("lib", i + 3)) {
        size_t j = i + 3;
        while (j < what.size() && (std::isalnum(static_cast<unsigned char>(what[j])) || what[j] == '_')) j++;
        if (what.compare(j, 3, ".so") != 0) continue;
        j += 3;
        while (j < what.size() && (what[j] == '.' || std::isdigit(static_cast<unsigned char>(what[j])))) j++;
        if (what.compare(i, 14, "libonnxruntime") != 0) lib = what.substr(i, j - i);   // not its own libraries
    }
    auto has = [&](const char* x) { return what.find(x) != std::string::npos; };
    if (has("no CUDA-capable device") || has("FromProviderOptions")) return "no NVIDIA graphics card found (or none with that number)";
    if (has("driver version is insufficient")) return "the NVIDIA driver is too old for CUDA 13";
    if (lib.rfind("libcuda.so", 0) == 0) return "no NVIDIA driver (" + lib + " not found)";
    if (has("cudnn") || has("cuDNN")) return "cuDNN 9 for CUDA 13 not found (libcudnn.so.9)";
    if (lib.rfind("libcublas", 0) == 0 || lib.rfind("libcudart", 0) == 0 || lib.rfind("libcurand", 0) == 0 || lib.rfind("libcufft", 0) == 0)
        return "CUDA 13 libraries not found (" + lib + ")";
    if (has("providers_cuda")) return "ONNX Runtime's CUDA provider could not be loaded" + (lib.empty() ? "" : " (" + lib + ")");
    const std::string l = what.substr(0, what.find('\n'));
    return l.size() > 300 ? l.substr(0, 300) + "…" : l;
}

namespace {
constexpr size_t kMaxBatch = 32;   // more than the threads that ask at once on a desktop
constexpr int kWorkers = 2;        // one batch on the GPU while the next one is put together

size_t elem_size(Tensor::Type t) { return t == Tensor::I64 ? 8 : 4; }
ONNXTensorElementDataType onnx_type(Tensor::Type t) { return t == Tensor::I64 ? ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64 : ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT; }
size_t count_of(const std::vector<int64_t>& shape, size_t from = 0) {
    size_t n = 1;
    for (size_t i = from; i < shape.size(); i++) n *= size_t(shape[i]);
    return n;
}
bool same_shapes(const std::vector<Tensor>& a, const std::vector<Tensor>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) if (a[i].type != b[i].type || a[i].shape != b[i].shape) return false;
    return true;
}

struct Job {
    const std::vector<Tensor>* in = nullptr;
    std::vector<std::vector<float>> out;
    std::exception_ptr error;
    bool done = false;
};

struct OrtModel : Model {
    Ort::Session session{nullptr};
    Ort::MemoryInfo host = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    std::vector<std::string> in_names, out_names;
    std::vector<const char*> in_ptrs, out_ptrs;
    std::atomic<bool> batchable{true};
    std::mutex mu;
    std::condition_variable cv_work, cv_done;
    std::deque<Job*> queue;
    bool stopping = false;
    std::vector<std::thread> workers;

    OrtModel(const std::string& path, const std::string& device) {
        std::string bytes, err;
        if (!platform::read_file(path, bytes, err)) throw std::runtime_error("ONNX Runtime, loading " + path + ": " + err);
        env();                                                          // the runtime's logger first: everything below logs
        Ort::SessionOptions so;
        so.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        // the provider library is loaded (CreateCUDAProviderOptions) and the card looked for (device_id checked by
        // UpdateCUDAProviderOptions) before the session: all of it in the try
        const OrtApi& api = Ort::GetApi();
        OrtCUDAProviderOptionsV2* cuda = nullptr;
        struct Release { const OrtApi& a; OrtCUDAProviderOptionsV2*& c; ~Release() { if (c) a.ReleaseCUDAProviderOptions(c); } } release{api, cuda};
        try {
            Ort::ThrowOnError(api.CreateCUDAProviderOptions(&cuda));
            const std::string id = device.size() > 5 ? device.substr(5) : "0";
            const char* keys[] = {"device_id"};
            const char* vals[] = {id.c_str()};
            Ort::ThrowOnError(api.UpdateCUDAProviderOptions(cuda, keys, vals, 1));
            so.AppendExecutionProvider_CUDA_V2(*cuda);
            session = Ort::Session(env(), bytes.data(), bytes.size(), so);
        } catch (const Ort::Exception& e) {
            throw std::runtime_error(explain(e.what()));
        }
        Ort::AllocatorWithDefaultOptions alloc;
        for (size_t i = 0; i < session.GetInputCount(); i++) {
            in_names.push_back(session.GetInputNameAllocated(i, alloc).get());
            const auto shape = session.GetInputTypeInfo(i).GetTensorTypeAndShapeInfo().GetShape();
            if (shape.empty() || shape[0] != -1) batchable = false;     // a fixed first dimension: one at a time
        }
        for (size_t i = 0; i < session.GetOutputCount(); i++) out_names.push_back(session.GetOutputNameAllocated(i, alloc).get());
        for (auto& n : in_names) in_ptrs.push_back(n.c_str());
        for (auto& n : out_names) out_ptrs.push_back(n.c_str());
        // one run on zeros now: what is missing only at run time (cuDNN is loaded on the first convolution) fails here,
        // where the caller can still take the CPU instead
        {
            std::vector<std::vector<char>> bufs;
            std::vector<std::vector<int64_t>> shapes;
            std::vector<Tensor> zero;
            std::vector<Tensor::Type> types;
            for (size_t i = 0; i < in_names.size(); i++) {
                const Ort::TypeInfo ti = session.GetInputTypeInfo(i);     // kept: the shape info below is a view into it
                const auto info = ti.GetTensorTypeAndShapeInfo();
                std::vector<int64_t> shape = info.GetShape();
                for (auto& d : shape) if (d < 1) d = 1;
                types.push_back(info.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64 ? Tensor::I64 : Tensor::F32);
                bufs.emplace_back(count_of(shape) * elem_size(types.back()), 0);
                shapes.push_back(shape);
            }
            for (size_t i = 0; i < bufs.size(); i++) zero.push_back(Tensor{types[i], shapes[i], bufs[i].data()});
            try { run_now(zero); } catch (const std::exception& e) { throw std::runtime_error(explain(e.what())); }
        }
        if (batchable) for (int i = 0; i < kWorkers; i++) workers.emplace_back([this] { work(); });
    }

    ~OrtModel() override {
        { std::lock_guard<std::mutex> l(mu); stopping = true; }
        cv_work.notify_all();
        for (auto& t : workers) t.join();
        if (g_exiting) session.release();
    }

    int requests() const override { return int(kMaxBatch) * kWorkers; }

    std::vector<std::vector<float>> run(const std::vector<Tensor>& inputs) override {
        bool one = batchable;
        for (auto& t : inputs) if (t.shape.empty() || t.shape[0] != 1) one = false;
        if (!one) return run_now(inputs);
        Job j;
        j.in = &inputs;
        { std::lock_guard<std::mutex> l(mu); queue.push_back(&j); }
        cv_work.notify_one();
        std::unique_lock<std::mutex> l(mu);
        cv_done.wait(l, [&] { return j.done; });
        if (j.error) std::rethrow_exception(j.error);
        return std::move(j.out);
    }

    // one run of the session on host tensors
    std::vector<Ort::Value> infer(std::vector<Ort::Value>& in) {
        try {
            return session.Run(Ort::RunOptions{nullptr}, in_ptrs.data(), in.data(), in.size(), out_ptrs.data(), out_ptrs.size());
        } catch (const Ort::Exception& e) {
            throw std::runtime_error(std::string("ONNX Runtime, inference: ") + e.what());
        }
    }
    static const float* floats(Ort::Value& v, size_t& n) {
        auto info = v.GetTensorTypeAndShapeInfo();
        if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) throw std::runtime_error("ONNX Runtime: an output is not float32");
        n = info.GetElementCount();
        return v.GetTensorData<float>();
    }

    std::vector<std::vector<float>> run_now(const std::vector<Tensor>& inputs) {
        std::vector<Ort::Value> in;
        for (auto& t : inputs)
            in.push_back(Ort::Value::CreateTensor(host, const_cast<void*>(t.data), count_of(t.shape) * elem_size(t.type), t.shape.data(), t.shape.size(), onnx_type(t.type)));
        auto out = infer(in);
        std::vector<std::vector<float>> r(out.size());
        for (size_t i = 0; i < out.size(); i++) {
            size_t n = 0;
            const float* f = floats(out[i], n);
            r[i].assign(f, f + n);
        }
        return r;
    }

    void run_batch(const std::vector<Job*>& b) {
        if (b.size() == 1 || !batchable) {
            for (auto* j : b) {
                try { j->out = run_now(*j->in); } catch (...) { j->error = std::current_exception(); }
            }
            return;
        }
        const size_t n = b.size();
        const std::vector<Tensor>& first = *b[0]->in;
        std::vector<std::vector<char>> bufs(first.size());
        std::vector<std::vector<int64_t>> shapes(first.size());
        std::vector<Ort::Value> in;
        for (size_t i = 0; i < first.size(); i++) {
            const size_t bytes = count_of(first[i].shape) * elem_size(first[i].type);
            bufs[i].resize(n * bytes);
            for (size_t k = 0; k < n; k++) std::memcpy(bufs[i].data() + k * bytes, (*b[k]->in)[i].data, bytes);
            shapes[i] = first[i].shape;
            shapes[i][0] = int64_t(n);
            in.push_back(Ort::Value::CreateTensor(host, bufs[i].data(), bufs[i].size(), shapes[i].data(), shapes[i].size(), onnx_type(first[i].type)));
        }
        auto out = infer(in);
        for (auto& o : out) {
            const auto shape = o.GetTensorTypeAndShapeInfo().GetShape();
            if (shape.empty() || shape[0] != int64_t(n)) {           // an output not per picture: never batch this model
                batchable = false;
                return run_batch(b);
            }
        }
        for (auto* j : b) j->out.resize(out.size());
        for (size_t i = 0; i < out.size(); i++) {
            size_t total = 0;
            const float* f = floats(out[i], total);
            const size_t per = total / n;
            for (size_t k = 0; k < n; k++) b[k]->out[i].assign(f + k * per, f + (k + 1) * per);
        }
    }

    void work() {
        for (;;) {
            std::vector<Job*> b;
            {
                std::unique_lock<std::mutex> l(mu);
                cv_work.wait(l, [&] { return stopping || !queue.empty(); });
                if (queue.empty()) return;
                const std::vector<Tensor>& like = *queue.front()->in;
                for (auto it = queue.begin(); it != queue.end() && b.size() < kMaxBatch;) {
                    if (same_shapes(*(*it)->in, like)) { b.push_back(*it); it = queue.erase(it); } else ++it;
                }
            }
            try { run_batch(b); } catch (...) { for (auto* j : b) if (!j->error && j->out.empty()) j->error = std::current_exception(); }
            { std::lock_guard<std::mutex> l(mu); for (auto* j : b) j->done = true; }
            cv_done.notify_all();
        }
    }
};
}  // namespace

std::unique_ptr<Model> open(const std::string& onnx, const std::string& device, const std::string&) { return std::make_unique<OrtModel>(onnx, device); }

}  // namespace kp::ai::backend::onnxruntime
