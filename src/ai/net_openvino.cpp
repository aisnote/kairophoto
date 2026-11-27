// net_openvino.cpp — Net through OpenVINO's C API (the C++ API cannot be used across compilers: OpenVINO's Windows
// build is made with MSVC, this program with MinGW).
#include "ai/backend.hpp"
#include <openvino/c/openvino.h>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <stdexcept>

namespace kp::ai::backend::openvino {

static void check(ov_status_e s, const char* what) {
    if (s == OK) return;
    const char* msg = ov_get_last_err_msg();
    throw std::runtime_error(std::string("OpenVINO, ") + what + ": " + (msg && *msg ? msg : ov_get_error_info(s)));
}

// one core for the process: it loads the device plugins once
static ov_core_t* core() {
    static ov_core_t* c = [] {
        ov_core_t* x = nullptr;
        check(ov_core_create(&x), "starting");
        return x;
    }();
    return c;
}

bool available() { return true; }
std::string version() {
    ov_version_t v;
    if (ov_get_openvino_version(&v) != OK) return "";
    std::string s = v.buildNumber ? v.buildNumber : "";
    ov_version_free(&v);
    return s;
}

struct OvModel : Model {
    ov_compiled_model_t* compiled = nullptr;
    std::vector<ov_infer_request_t*> all, idle;
    size_t outputs = 0;
    std::mutex mu;
    std::condition_variable cv;
    OvModel(const std::string& xml, const std::string& device, const std::string& cache);
    ~OvModel() override;
    std::vector<std::vector<float>> run(const std::vector<Tensor>& inputs) override;
    int requests() const override { return int(all.size()); }
};

std::unique_ptr<Model> open(const std::string& xml, const std::string& device, const std::string& cache) { return std::make_unique<OvModel>(xml, device, cache); }

OvModel::OvModel(const std::string& xml, const std::string& device, const std::string& cache) {
    // throughput: the device runs several requests at once, each on part of the cores; the callers are many threads
    std::vector<ov_property_t> props = {{"PERFORMANCE_HINT", "THROUGHPUT"}};
    // on the CPU, the second hardware thread of each core too: measured +17% for CLIP's image encoder (6-core Xeon)
    if (device == "CPU") props.push_back({"ENABLE_HYPER_THREADING", "YES"});
    if (!cache.empty()) props.push_back({"CACHE_DIR", cache.c_str()});
    check(ov_core_compile_model_from_file_props(core(), xml.c_str(), device.c_str(), props.size(), props.data(), &compiled), ("loading " + xml).c_str());
    char* n = nullptr;
    int count = 4;
    if (ov_compiled_model_get_property(compiled, "OPTIMAL_NUMBER_OF_INFER_REQUESTS", &n) == OK && n) { count = std::max(1, std::atoi(n)); ov_free(n); }
    check(ov_compiled_model_outputs_size(compiled, &outputs), "counting outputs");
    for (int i = 0; i < count; i++) {
        ov_infer_request_t* r = nullptr;
        check(ov_compiled_model_create_infer_request(compiled, &r), "making a request");
        all.push_back(r);
    }
    idle = all;
}

OvModel::~OvModel() {
    for (auto* r : all) ov_infer_request_free(r);
    if (compiled) ov_compiled_model_free(compiled);
}

std::vector<std::vector<float>> OvModel::run(const std::vector<Tensor>& inputs) {
    ov_infer_request_t* r = nullptr;
    {
        std::unique_lock<std::mutex> l(mu);
        cv.wait(l, [&] { return !idle.empty(); });
        r = idle.back();
        idle.pop_back();
    }
    struct Give {
        OvModel* p; ov_infer_request_t* r;
        ~Give() { std::lock_guard<std::mutex> l(p->mu); p->idle.push_back(r); p->cv.notify_one(); }
    } give{this, r};
    std::vector<ov_tensor_t*> made;
    struct Free { std::vector<ov_tensor_t*>& t; ~Free() { for (auto* x : t) ov_tensor_free(x); } } free_them{made};
    for (size_t i = 0; i < inputs.size(); i++) {
        ov_shape_t shape;
        check(ov_shape_create(int64_t(inputs[i].shape.size()), inputs[i].shape.data(), &shape), "input shape");
        ov_tensor_t* t = nullptr;
        const ov_status_e s = ov_tensor_create_from_host_ptr(inputs[i].type == Tensor::I64 ? I64 : F32, shape, const_cast<void*>(inputs[i].data), &t);
        ov_shape_free(&shape);
        check(s, "input tensor");
        made.push_back(t);
        check(ov_infer_request_set_input_tensor_by_index(r, i, t), "setting an input");
    }
    check(ov_infer_request_infer(r), "inference");
    std::vector<std::vector<float>> out(outputs);
    for (size_t i = 0; i < outputs; i++) {
        ov_tensor_t* t = nullptr;
        check(ov_infer_request_get_output_tensor_by_index(r, i, &t), "an output");
        made.push_back(t);
        size_t n = 0;
        void* d = nullptr;
        check(ov_tensor_get_size(t, &n), "output size");
        check(ov_tensor_data(t, &d), "output data");
        const float* f = static_cast<const float*>(d);
        out[i].assign(f, f + n);
    }
    return out;
}

}  // namespace kp::ai::backend::openvino
