// net.hpp — one neural network compiled for this machine (OpenVINO, CPU unless asked otherwise; on device CUDA, ONNX
// Runtime on NVIDIA graphics for a model with an .onnx beside it), callable from any thread. Built with neither runtime,
// available() is false and nothing else may be called.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kp::ai {

bool available();                         // this build has OpenVINO or ONNX Runtime
std::string runtime_version();            // "2026.4.1-..." or ""

// NVIDIA graphics (device CUDA). When it cannot be used (no NVIDIA card or driver, CUDA or cuDNN libraries missing) the
// models run on the CPU (OpenVINO) instead, and this says why; "" when CUDA was not asked or worked.
std::string gpu_fallback();
bool gpu_build();                         // this build has ONNX Runtime
// whether `device` (CUDA, CUDA:1) opens the model `onnx`: "" if it does, else why not
std::string gpu_check(const std::string& onnx, const std::string& device);

struct Tensor {
    enum Type { F32, I64 } type = F32;
    std::vector<int64_t> shape;
    const void* data = nullptr;           // shape's product elements of `type`, kept alive by the caller during run()
};

class Net {
  public:
    // xml: the model (its .bin beside it). device: "CPU", "GPU", "NPU", "AUTO", or "CUDA" ("CUDA:1"): NVIDIA graphics.
    // cache: compiled models kept there ("" none).
    Net(const std::string& xml, const std::string& device, const std::string& cache);
    ~Net();
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;
    // Runs the network on `inputs` (in the model's input order); each output comes back as floats. Throws on error.
    std::vector<std::vector<float>> run(const std::vector<Tensor>& inputs);
    int requests() const;                 // inference requests in the pool (what the device runs best in parallel)
  private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

}  // namespace kp::ai
