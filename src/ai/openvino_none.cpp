// openvino_none.cpp — a build without OpenVINO (no KAIROPHOTO_OPENVINO_DIR).
#include <stdexcept>
#include "ai/backend.hpp"

namespace kp::ai::backend::openvino {
bool available() { return false; }
std::string version() { return ""; }
std::unique_ptr<Model> open(const std::string&, const std::string&, const std::string&) { throw std::runtime_error("this build of kairophoto has no OpenVINO"); }
}  // namespace kp::ai::backend::openvino
