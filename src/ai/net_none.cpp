// net_none.cpp — Net in a build without OpenVINO: nothing to run.
#include "ai/net.hpp"
#include <stdexcept>

namespace kp::ai {

bool available() { return false; }
std::string runtime_version() { return ""; }
struct Net::Impl {};
Net::Net(const std::string&, const std::string&, const std::string&) { throw std::runtime_error("this build of kairophoto has no OpenVINO"); }
Net::~Net() = default;
std::vector<std::vector<float>> Net::run(const std::vector<Tensor>&) { return {}; }
int Net::requests() const { return 0; }

}  // namespace kp::ai
