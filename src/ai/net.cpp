// net.cpp — which runtime runs a model. On "CUDA" a model with an .onnx beside its .xml runs on ONNX Runtime (the
// GPU); the others (the small face networks, OpenVINO IR only) stay on OpenVINO's CPU.
#include "ai/net.hpp"
#include <mutex>
#include <stdexcept>
#include "ai/backend.hpp"
#include "platform/platform.hpp"

namespace kp::ai {

bool available() { return backend::openvino::available() || backend::onnxruntime::available(); }

std::string runtime_version() {
    std::string s;
    if (backend::openvino::available()) s = "OpenVINO " + backend::openvino::version();
    if (backend::onnxruntime::available()) s += (s.empty() ? "" : ", ") + std::string("ONNX Runtime ") + backend::onnxruntime::version();
    return s;
}

namespace {
std::mutex g_mu;
std::string g_fallback;                   // why CUDA was given up for the CPU: then for every model of the process
std::string first_line(const std::string& s) { return s.substr(0, s.find('\n')); }
}  // namespace

std::string gpu_fallback() { std::lock_guard<std::mutex> l(g_mu); return g_fallback; }
bool gpu_build() { return backend::onnxruntime::available(); }
std::string gpu_check(const std::string& onnx, const std::string& device) {
    if (!backend::onnxruntime::available()) return "this build has no ONNX Runtime";
    try { backend::onnxruntime::open(onnx, device, ""); return ""; } catch (const std::exception& e) { return first_line(e.what()); }
}

struct Net::Impl { std::unique_ptr<backend::Model> m; };

Net::Net(const std::string& xml, const std::string& device, const std::string& cache) : p_(std::make_unique<Impl>()) {
    if (backend::onnxruntime::takes(device)) {
        const std::string onnx = (xml.size() > 4 && xml.compare(xml.size() - 4, 4, ".xml") == 0 ? xml.substr(0, xml.size() - 4) : xml) + ".onnx";
        if (platform::exists(onnx) && gpu_fallback().empty()) {
            try {
                p_->m = backend::onnxruntime::open(onnx, device, cache);
                return;
            } catch (const std::exception& e) {
                if (!backend::openvino::available()) throw;
                std::lock_guard<std::mutex> l(g_mu);              // the CPU instead, for this model and the next ones
                if (g_fallback.empty()) g_fallback = first_line(e.what());
            }
        }
        if (!backend::openvino::available()) throw std::runtime_error("no " + onnx + ", and this build has no OpenVINO for " + xml);
        p_->m = backend::openvino::open(xml, "CPU", cache);
        return;
    }
    if (!backend::openvino::available()) throw std::runtime_error("this build of kairophoto has no OpenVINO (device " + device + ")");
    p_->m = backend::openvino::open(xml, device, cache);
}

Net::~Net() = default;
std::vector<std::vector<float>> Net::run(const std::vector<Tensor>& inputs) { return p_->m->run(inputs); }
int Net::requests() const { return p_->m->requests(); }

}  // namespace kp::ai
