// vision.hpp — what the networks tell about a picture: a CLIP embedding (what it shows, comparable with text), faces.
#pragma once
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "ai/net.hpp"
#include "core/image.hpp"

namespace kp::ai {

constexpr int kEmbedDim = 512;

// The BERT word-piece tokenizer of Chinese-CLIP (vocab.txt): Chinese characters one by one, other words in pieces.
class Tokenizer {
  public:
    explicit Tokenizer(const std::string& vocab_path);
    // [CLS] tokens [SEP], padded with 0 to `context`; mask 1 where there is a token
    void encode(const std::string& text, int context, std::vector<int64_t>& ids, std::vector<int64_t>& mask) const;
  private:
    std::unordered_map<std::string, int64_t> vocab_;
    int64_t cls_ = 101, sep_ = 102, unk_ = 100;
};

// Chinese-CLIP ViT-B/16: pictures and texts in one space; cosine similarity says how well they match.
class Clip {
  public:
    // dir: image.xml, text.xml, vocab.txt; each encoder is loaded on its first use (search needs only the text one)
    Clip(const std::string& dir, const std::string& device, const std::string& cache);
    std::vector<float> image(const Image& img);          // normalised, kEmbedDim
    std::vector<float> text(const std::string& text);    // normalised, kEmbedDim
    static constexpr int kContext = 52;
  private:
    std::unique_ptr<Net> image_, text_;
    std::unique_ptr<Tokenizer> tok_;
    std::string dir_, device_, cache_;
    std::once_flag image_once_, text_once_;
};

struct Faces {
    int count = 0;
    double largest = 0;                                  // the largest face's share of the picture's area
};

// face-detection-retail-0004 (Open Model Zoo): faces of 30 px and more at 300 x 300
struct FaceBox { float x0, y0, x1, y1, conf; };          // in parts of the picture's width and height

class FaceDetector {
  public:
    FaceDetector(const std::string& xml, const std::string& device, const std::string& cache);
    Faces detect(const Image& img, float min_confidence = 0.6f);
    std::vector<FaceBox> boxes(const Image& img, float min_confidence);
  private:
    std::unique_ptr<Net> net_;
};

// person-detection-0202 (Open Model Zoo): people, whole or in part, from any side (also from behind, far away), at 512 x 512
class PersonDetector {
  public:
    PersonDetector(const std::string& xml, const std::string& device, const std::string& cache);
    // people found in the whole picture, else in its four quarters (each 3/5 of it, overlapping: a small figure far away
    // is found there); 0: nobody
    int count(const Image& img, float min_confidence = 0.4f);
    // where they are: the whole picture and its quarters looked at, the same person perhaps more than once
    std::vector<FaceBox> boxes(const Image& img, float min_confidence);
  private:
    std::vector<FaceBox> find(const Image& img, float min_confidence);
    int run(const Image& img, float min_confidence);
    std::unique_ptr<Net> net_;
};

// Who a face is: landmarks-regression-retail-0009 finds the eyes, nose and mouth corners, the face is turned and scaled
// so that they sit where they should, and face-reidentification-retail-0095 (Open Model Zoo) gives a 256-number
// description; two faces of one person have descriptions close together (cosine similarity).
class FaceEmbedder {
  public:
    FaceEmbedder(const std::string& face_dir, const std::string& device, const std::string& cache);
    static constexpr int kDim = 256, kSize = 128;
    // false when the face is no good for telling who it is (turned away, too small); `aligned`: the 128 x 128 face
    bool embed(const Image& img, const FaceBox& box, std::vector<float>& out, Image* aligned, std::string* why = nullptr);
  private:
    std::unique_ptr<Net> landmarks_, reid_;
};

// Where the models are: $KAIROPHOTO_MODELS, a models folder next to the program, or in the catalogue's folder. "" if none.
std::string find_models(const std::string& data_dir);

Image resize_exact(const Image& src, int w, int h);      // bilinear, either way

}  // namespace kp::ai
