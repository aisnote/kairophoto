// backend.hpp — the runtimes a Net can run on. net.cpp picks one per model; each runtime is one file
// (net_openvino.cpp, net_onnxruntime.cpp), or its *_none.cpp stand-in when the build does not have it.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "ai/net.hpp"

namespace kp::ai::backend {

struct Model {
    virtual ~Model() = default;
    virtual std::vector<std::vector<float>> run(const std::vector<Tensor>& inputs) = 0;
    virtual int requests() const = 0;
};

namespace openvino {
bool available();
std::string version();
std::unique_ptr<Model> open(const std::string& xml, const std::string& device, const std::string& cache);
}  // namespace openvino

// NVIDIA graphics through ONNX Runtime's CUDA provider: devices "CUDA" (or "CUDA:1" for the second card)
namespace onnxruntime {
bool available();
std::string version();
bool takes(const std::string& device);
std::unique_ptr<Model> open(const std::string& onnx, const std::string& device, const std::string& cache);
}  // namespace onnxruntime

}  // namespace kp::ai::backend
