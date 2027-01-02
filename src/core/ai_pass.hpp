// ai_pass.hpp — the second look at each file, with neural networks (OpenVINO): faces, what the picture shows (people,
// landscape, document, food, pet), and a CLIP embedding for search by description. Works from the thumbnails in the
// catalogue, never the files; resumable like the scan.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include "core/library.hpp"

namespace kp {

struct AiOptions {
    int threads = 0;                     // 0: one per hardware thread
    std::string device;                  // "" : the catalogue's setting, else "CPU"
    std::atomic<bool>* stop = nullptr;
};
struct AiProgress { int64_t todo = 0, done = 0, errors = 0; double seconds = 0; bool faces = false; };   // faces: the second stage
struct AiReport {
    bool available = false;              // OpenVINO in this build and the models found
    std::string why_not, models, device, runtime;
    std::string fallback;                // device CUDA asked and not usable: why (device then says CPU)
    bool automatic = false;              // no device asked or set: chosen by this build and machine
    int64_t todo = 0, done = 0, errors = 0;
    double seconds = 0, load_seconds = 0;
    bool stopped = false;
    int groups = 0;
    // who is in the photos: the faces described, and the persons (in two pictures or more) after sorting them
    bool faces_available = false;
    int64_t face_photos = 0, faces = 0, persons = 0;
    double face_seconds = 0;
};

AiReport ai_pass(Library& lib, const AiOptions& opt, const std::function<void(const AiProgress&)>& progress);

// Text search: the CLIP text encoder, loaded once per process. Throws when there is no AI.
std::vector<float> text_embedding(Library& lib, const std::string& text);
// Whether a photo shows anyone, from the side, from behind or far away too (person-detection-0202 on the picture decoded
// at about 1600 px, whole and by quarters): 1 yes, 0 nobody, -1 it cannot be read, -2 no person model or no AI runtime
int shows_people(Library& lib, const std::string& path, const std::string& ext);
// The best part of a photo with nobody in it, nearly square, as parts of the picture (for a film's stop where every photo has
// people): away from every person and face found, looked at again by itself, and showing a landscape, a place, food or a pet,
// not a document, a screen or a thing. worth: to choose among photos. 1 found, 0 none, -1 cannot be read, -2 no models
struct PhotoPart { double x = 0, y = 0, w = 1, h = 1, worth = 0; };
int part_without_people(Library& lib, const std::string& path, const std::string& ext, PhotoPart& part);
// what ai_pass would say about the AI: available, models folder, device (for doctor and status)
AiReport ai_status(Library& lib);

}  // namespace kp
