// onnxruntime_none.cpp — a build without ONNX Runtime (no KAIROPHOTO_ONNXRUNTIME_DIR): no NVIDIA graphics.
#include <stdexcept>
#include "ai/backend.hpp"

namespace kp::ai::backend::onnxruntime {
bool available() { return false; }
std::string version() { return ""; }
bool takes(const std::string&) { return false; }
std::unique_ptr<Model> open(const std::string&, const std::string&, const std::string&) { throw std::runtime_error("this build of kairophoto has no ONNX Runtime"); }
}  // namespace kp::ai::backend::onnxruntime
