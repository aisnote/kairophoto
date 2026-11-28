// places.hpp — the town a GPS position is in, offline: GeoNames' places of 1000 people or more (models/places.tsv,
// tools/make_places.py), the nearest within 30 km.
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace kp {

struct Place {
    std::string name, zh, state, cc, country, country_zh;
    double km = 0;
    std::string label() const;           // "普莱森顿 · 加利福尼亚州 · 美国" (Chinese names where there are some; a US state too)
    std::string label_en() const;        // "Pleasanton, California, United States"
};

class Places {
  public:
    bool load(const std::string& tsv_path, std::string& error);
    bool loaded() const { return !rows_.empty(); }
    // the nearest place within max_km; false when there is none
    bool nearest(double lat, double lon, Place& out, double max_km = 30) const;
  private:
    struct Row { float lat, lon; uint32_t name, zh, state; char cc[3]; };
    std::vector<Row> rows_;
    std::string strings_;                // the names, NUL-separated
    std::unordered_map<int, std::vector<uint32_t>> grid_;   // (lat, lon) in whole degrees -> rows
    std::unordered_map<std::string, std::pair<std::string, std::string>> countries_;   // code -> name, Chinese name
    const char* str(uint32_t at) const { return strings_.c_str() + at; }
};

// models/places.tsv next to the AI models, or "" when there is none
std::string find_places(const std::string& data_dir);

}  // namespace kp
