"""export_models.py <out folder> — the models kairophoto runs with OpenVINO, made once.

- clip/: Chinese-CLIP ViT-B/16 (OFA-Sys/chinese-clip-vit-base-patch16, Apache 2.0): the image encoder (pixel values,
  1 x 3 x 224 x 224, CLIP's normalisation) and the text encoder (token ids and their mask, 1 x 52) as OpenVINO IR,
  each giving the 512-number embedding (not normalised); their weights compressed to 8 bits (NNCF, no data needed).
  vocab.txt: the BERT word pieces of the tokenizer. reference.json: embeddings of a test picture and a few texts, to
  check the C++ side against (kp_tests --clip).
- face/: face-detection-retail-0004 (finds faces), landmarks-regression-retail-0009 (eyes, nose, mouth corners) and
  face-reidentification-retail-0095 (who a face is) from the Open Model Zoo (Apache 2.0), downloaded as they are.
- places.tsv is made by tools/make_places.py (GeoNames).
- --onnx: also clip/image.onnx, the image encoder for NVIDIA graphics (device CUDA, ONNX Runtime): any batch size,
  attention fused and the weights in 16 bits (float32 in and out). --onnx-only: that and the reference, nothing else.

Needs: torch (CPU), transformers, openvino, nncf, pillow; for --onnx also onnx, onnxruntime(-gpu).
"""
import json, os, shutil, sys, urllib.request

import numpy as np
import torch
import openvino as ov
import nncf
from PIL import Image
from transformers import ChineseCLIPModel, ChineseCLIPProcessor

NAME = "OFA-Sys/chinese-clip-vit-base-patch16"
CONTEXT = 52
OMZ = "https://storage.openvinotoolkit.org/repositories/open_model_zoo/2023.0/models_bin/1"
FACE_MODELS = ("face-detection-retail-0004", "landmarks-regression-retail-0009", "face-reidentification-retail-0095")
PERSON_MODEL = "person-detection-0202"      # models/person: people from any side (the journey film's photos without people)


class ImageEncoder(torch.nn.Module):
    def __init__(self, m):
        super().__init__()
        self.m = m

    def forward(self, pixel_values):
        f = self.m.get_image_features(pixel_values=pixel_values)
        return f if torch.is_tensor(f) else f.pooler_output


class TextEncoder(torch.nn.Module):
    def __init__(self, m):
        super().__init__()
        self.m = m

    def forward(self, input_ids, attention_mask):
        # Chinese-CLIP's text embedding: the [CLS] token through the projection (spelt out: get_text_features of some
        # transformers versions (4.57) gives None there)
        h = self.m.text_model(input_ids=input_ids, attention_mask=attention_mask, token_type_ids=torch.zeros_like(input_ids))[0]
        return self.m.text_projection(h[:, 0, :])


def export_onnx(model, clip_dir):
    from onnxruntime.transformers.optimizer import optimize_model
    raw = os.path.join(clip_dir, "image.fp32.onnx")
    with torch.no_grad():
        torch.onnx.export(ImageEncoder(model), (torch.zeros(2, 3, 224, 224),), raw, input_names=["pixel_values"], output_names=["image_embeds"],
                          dynamic_axes={"pixel_values": {0: "n"}, "image_embeds": {0: "n"}}, opset_version=17, dynamo=False)
    opt = optimize_model(raw, model_type="vit", num_heads=12, hidden_size=768)
    opt.convert_float_to_float16(keep_io_types=True)
    opt.save_model_to_file(os.path.join(clip_dir, "image.onnx"))
    os.remove(raw)


def main(out, onnx=False, onnx_only=False):
    clip_dir, face_dir = os.path.join(out, "clip"), os.path.join(out, "face")
    os.makedirs(clip_dir, exist_ok=True)
    os.makedirs(face_dir, exist_ok=True)
    model = ChineseCLIPModel.from_pretrained(NAME).eval()
    proc = ChineseCLIPProcessor.from_pretrained(NAME)
    if onnx or onnx_only:
        export_onnx(model, clip_dir)
    if not onnx_only:
        export_ir(model, proc, clip_dir)
    write_reference(model, proc, clip_dir)
    if not onnx_only:
        for m in FACE_MODELS:
            for ext in ("xml", "bin"):
                urllib.request.urlretrieve(f"{OMZ}/{m}/FP16/{m}.{ext}", os.path.join(face_dir, f"{m}.{ext}"))
        person_dir = os.path.join(out, "person")
        os.makedirs(person_dir, exist_ok=True)
        for ext in ("xml", "bin"):
            urllib.request.urlretrieve(f"{OMZ}/{PERSON_MODEL}/FP16/{PERSON_MODEL}.{ext}", os.path.join(person_dir, f"{PERSON_MODEL}.{ext}"))
    print("models written to", out)


def export_ir(model, proc, clip_dir):
    with torch.no_grad():
        img = ov.convert_model(ImageEncoder(model), example_input=torch.zeros(1, 3, 224, 224), input=[ov.PartialShape([-1, 3, 224, 224])])
        ids = torch.ones(1, CONTEXT, dtype=torch.int64)
        txt = ov.convert_model(TextEncoder(model), example_input=(ids, ids), input=[(ov.PartialShape([-1, CONTEXT]), ov.Type.i64), (ov.PartialShape([-1, CONTEXT]), ov.Type.i64)])
    img.inputs[0].get_tensor().set_names({"pixel_values"})
    txt.inputs[0].get_tensor().set_names({"input_ids"})
    txt.inputs[1].get_tensor().set_names({"attention_mask"})
    ov.save_model(nncf.compress_weights(img), os.path.join(clip_dir, "image.xml"))
    ov.save_model(nncf.compress_weights(txt), os.path.join(clip_dir, "text.xml"))
    shutil.copy(proc.tokenizer.vocab_file, os.path.join(clip_dir, "vocab.txt"))


def write_reference(model, proc, clip_dir):
    # reference: a picture made of plain colour bands (the same bytes on both sides) and a few texts
    w, h = 320, 240
    a = np.zeros((h, w, 3), np.uint8)
    for x in range(w):
        a[:, x] = [x * 255 // w, 128, 255 - x * 255 // w]
    a[60:180, 100:220] = [250, 200, 40]
    Image.fromarray(a).save(os.path.join(clip_dir, "reference.png"))
    texts = ["一张人物照片", "海边的日落", "a photo of a cat", "手机截图"]
    with torch.no_grad():
        pv = proc(images=Image.fromarray(a), return_tensors="pt")["pixel_values"]
        ie = ImageEncoder(model)(pv)[0].numpy()
        tok = proc.tokenizer(texts, padding="max_length", max_length=CONTEXT, truncation=True, return_tensors="pt")
        te = TextEncoder(model)(tok["input_ids"], tok["attention_mask"]).numpy()
    ref = {"context": CONTEXT, "image": ie.tolist(), "texts": texts, "text_ids": tok["input_ids"].tolist(), "text": te.tolist()}
    json.dump(ref, open(os.path.join(clip_dir, "reference.json"), "w", encoding="utf-8"), ensure_ascii=False)


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    main(args[0] if args else "models", onnx="--onnx" in sys.argv, onnx_only="--onnx-only" in sys.argv)
