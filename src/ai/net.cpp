// net.cpp — which runtime runs a model. On "CUDA" a model with an .onnx beside its .xml runs on ONNX Runtime (the
// GPU); the others (the small face networks, OpenVINO IR only) stay on OpenVINO's CPU.
#include "ai/net.hpp"
#include <stdexcept>
#include "ai/backend.hpp"
#include "platform/platform.hpp"

namespace kp::ai {

bool available() { return backend::openvino::available() || backend::onnxruntime::available(); }

std::string runtime_version() {
    std::string s;
    if (backend::openvino::available()) s = backend::openvino::version();
    if (backend::onnxruntime::available()) s += (s.empty() ? "" : ", ") + std::string("ONNX Runtime ") + backend::onnxruntime::version();
    return s;
}

struct Net::Impl { std::unique_ptr<backend::Model> m; };

Net::Net(const std::string& xml, const std::string& device, const std::string& cache) : p_(std::make_unique<Impl>()) {
    if (backend::onnxruntime::takes(device)) {
        const std::string onnx = (xml.size() > 4 && xml.compare(xml.size() - 4, 4, ".xml") == 0 ? xml.substr(0, xml.size() - 4) : xml) + ".onnx";
        if (platform::exists(onnx)) { p_->m = backend::onnxruntime::open(onnx, device, cache); return; }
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
