"""export_models.py <out folder> — the models kairophoto runs with OpenVINO, made once.

- clip/: Chinese-CLIP ViT-B/16 (OFA-Sys/chinese-clip-vit-base-patch16, Apache 2.0): the image encoder (pixel values,
  1 x 3 x 224 x 224, CLIP's normalisation) and the text encoder (token ids and their mask, 1 x 52) as OpenVINO IR,
  each giving the 512-number embedding (not normalised); their weights compressed to 8 bits (NNCF, no data needed).
  vocab.txt: the BERT word pieces of the tokenizer. reference.json: embeddings of a test picture and a few texts, to
  check the C++ side against (kp_tests --clip).
- face/: face-detection-retail-0004 (finds faces), landmarks-regression-retail-0009 (eyes, nose, mouth corners) and
  face-reidentification-retail-0095 (who a face is) from the Open Model Zoo (Apache 2.0), downloaded as they are.
- places.tsv is made by tools/make_places.py (GeoNames).

Needs: torch (CPU), transformers, openvino, nncf, pillow.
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
        f = self.m.get_text_features(input_ids=input_ids, attention_mask=attention_mask, token_type_ids=torch.zeros_like(input_ids))
        return f if torch.is_tensor(f) else f.pooler_output


def main(out):
    clip_dir, face_dir = os.path.join(out, "clip"), os.path.join(out, "face")
    os.makedirs(clip_dir, exist_ok=True)
    os.makedirs(face_dir, exist_ok=True)
    model = ChineseCLIPModel.from_pretrained(NAME).eval()
    proc = ChineseCLIPProcessor.from_pretrained(NAME)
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

    for m in FACE_MODELS:
        for ext in ("xml", "bin"):
            urllib.request.urlretrieve(f"{OMZ}/{m}/FP16/{m}.{ext}", os.path.join(face_dir, f"{m}.{ext}"))
    print("models written to", out)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "models")
