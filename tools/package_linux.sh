#!/usr/bin/env bash
# package_linux.sh <version> — dist/kairophoto-linux-x64-<version>.tar.xz and its NVIDIA add-on
# dist/kairophoto-linux-x64-cuda-<version>.tar.xz (fetched by get-cuda.sh from the release <tag>), from:
#   OUT       tools/build_linux_release.sh's out folder (build/kairophoto, heif/lib/libheif.so.1, licenses/)
#   STAGE     the same stage folder (openvino/lib/intel64, onnxruntime/lib, their headers)
#   MODELS    the models folder, with clip/image.onnx (tools/export_models.py --onnx)
#   OVLIC     OpenVINO's license folder (the pip wheel's openvino-*.dist-info/licenses)
#   ORTLIC    the folder with ONNX Runtime's LICENSE and ThirdPartyNotices.txt (its NuGet package)
#   TAG       the release on aisnote/kairophoto-app the add-on is downloaded from (default <version>-linux)
#   PATCHELF  patchelf (pip install patchelf)
set -euo pipefail
V=${1:?version, like v0.4.0}
TAG=${TAG:-$V-linux}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${OUT:?}" "${STAGE:?}" "${MODELS:?}" "${OVLIC:?}" "${ORTLIC:?}"
PATCHELF=${PATCHELF:-patchelf}
NAME=kairophoto-linux-x64-$V
ADDON=kairophoto-linux-x64-cuda-$V
D=$ROOT/dist/$NAME
A=$ROOT/dist/$ADDON
for x in "$D" "$A" "$D.tar.xz" "$A.tar.xz"; do [ ! -e "$x" ] || { echo "$x is there already: move it away first"; exit 1; }; done
mkdir -p "$D/lib" "$D/models/clip" "$D/models/face" "$D/models/person" "$D/licenses" "$A/lib" "$A/models/clip"

# the program: its libraries in lib/ beside it, nothing else on the search path
cp "$OUT/build/kairophoto" "$D/"
strip "$D/kairophoto"
"$PATCHELF" --set-rpath '$ORIGIN/lib' "$D/kairophoto"
cp -L "$OUT/heif/lib/libheif.so.1" "$D/lib/"
for f in libopenvino_c.so.2641 libopenvino.so.2641 libopenvino_intel_cpu_plugin.so libopenvino_intel_gpu_plugin.so \
         libopenvino_auto_plugin.so libopenvino_ir_frontend.so.2641 cache.json libtbb.so.12 libtbbbind_2_5.so.3 \
         libtbbmalloc.so.2 libhwloc.so.15; do
    cp -L "$STAGE/openvino/lib/intel64/$f" "$D/lib/"
done
cp -L "$STAGE/onnxruntime/lib/libonnxruntime.so" "$D/lib/libonnxruntime.so.1"
cp -L "$STAGE/onnxruntime/lib/libonnxruntime_providers_shared.so" "$D/lib/"
cp "$MODELS"/clip/{image.xml,image.bin,text.xml,text.bin,vocab.txt} "$D/models/clip/"
for m in face-detection-retail-0004 landmarks-regression-retail-0009 face-reidentification-retail-0095; do cp "$MODELS/face/$m".{xml,bin} "$D/models/face/"; done
cp "$MODELS/person/person-detection-0202".{xml,bin} "$D/models/person/"
mkdir -p "$D/models/music" "$D/models/sounds"
cp "$MODELS"/music/{music.tsv,road.ogg,aria.ogg,chill.ogg,balance.ogg} "$D/models/music/"
cp "$MODELS"/sounds/{whoosh.ogg,pop.ogg,open-globe.ogg,open-twist.ogg,flip.ogg,close.ogg} "$D/models/sounds/"
mkdir -p "$D/models/fonts"
cp "$MODELS"/fonts/*.woff2 "$MODELS"/fonts/OFL-*.txt "$D/models/fonts/"
cp "$MODELS/places.tsv" "$MODELS/cities.tsv" "$MODELS/world.json" "$D/models/"

# the add-on: ONNX Runtime's CUDA provider (it finds NVIDIA's libraries in lib/cuda, where get-cuda.sh puts them, or
# on the system) and the image encoder for it
cp -L "$STAGE/onnxruntime/lib/libonnxruntime_providers_cuda.so" "$A/lib/"
"$PATCHELF" --set-rpath '$ORIGIN/cuda' "$A/lib/libonnxruntime_providers_cuda.so"
cp "$MODELS/clip/image.onnx" "$A/models/clip/"

# scripts, with the versions get-cuda.sh was tested with
cp "$ROOT/tools/linux/get-ffmpeg.sh" "$D/"
sed -e "s|@ADDON_URL@|https://github.com/aisnote/kairophoto-app/releases/download/$TAG/$ADDON.tar.xz|" \
    -e "s|@CUDART@|${CUDART:-13.5.37}|" -e "s|@CUBLAS@|${CUBLAS:-13.10.1.6}|" -e "s|@CURAND@|${CURAND:-10.4.5.25}|" \
    -e "s|@CUDNN@|${CUDNN:-9.28.1.4}|" "$ROOT/tools/linux/get-cuda.sh" > "$D/get-cuda.sh"
chmod +x "$D/get-ffmpeg.sh" "$D/get-cuda.sh"

# licenses
cp "$OUT"/licenses/* "$D/licenses/"
rm -f "$D/licenses/GCC-runtime-library-exception.txt"     # the C++ runtime is the system's
cp "$OVLIC/LICENSE" "$D/licenses/OpenVINO-Apache-2.0.txt"
cp "$OVLIC/licensing/onetbb_third-party-programs.txt" "$D/licenses/oneTBB-third-party-programs.txt"
cp "$OVLIC/licensing/runtime-third-party-programs.txt" "$D/licenses/OpenVINO-runtime-third-party-programs.txt"
cp "$OVLIC/licensing/onednn_third-party-programs.txt" "$D/licenses/oneDNN-third-party-programs.txt"
cp "$ORTLIC/LICENSE" "$D/licenses/ONNXRuntime-MIT.txt"
cp "$ORTLIC/ThirdPartyNotices.txt" "$D/licenses/ONNXRuntime-ThirdPartyNotices.txt"
cp "$ROOT/third_party/LICENSE.httplib" "$D/licenses/cpp-httplib-MIT.txt"
sed -n '1,/\*\//p' "$ROOT/third_party/TinyEXIF.h" > "$D/licenses/TinyEXIF-BSD-2-Clause.txt"
cp "$OVLIC/LICENSE" "$D/licenses/Apache-2.0.txt"
cat > "$D/licenses/GeoNames-CC-BY-4.0.txt" <<'EOF'
models/places.tsv is made from GeoNames data (cities1000, admin1CodesASCII, countryInfo; https://www.geonames.org/),
licensed under the Creative Commons Attribution 4.0 License (https://creativecommons.org/licenses/by/4.0/). Changes:
only the name, a Chinese name, the state, the country and the position of each place are kept; Chinese names are
written in simplified characters with OpenCC's character table (Apache-2.0, https://github.com/BYVoid/OpenCC).
The data is provided "as is" without warranty or any representation of accuracy, timeliness or completeness.
EOF
{
  echo "KairoPhoto $V for Linux (x86-64). Copyright (C) 2026 aisnote. The source code: https://github.com/aisnote/kairophoto"
  echo "Licensed under the GNU Affero General Public License version 3 (below). A commercial licence (use without the"
  echo "AGPL's conditions, e.g. in closed-source products or services) is available: https://github.com/aisnote/kairophoto/issues"
  echo "The third-party components inside it, and their licenses, are listed in THIRD_PARTY_NOTICES.txt."
  echo
  cat "$ROOT/LICENSE"
} > "$D/LICENSE.txt"
cat > "$D/THIRD_PARTY_NOTICES.txt" <<EOF
Third-party software in KairoPhoto $V for Linux
===============================================

Linked into kairophoto:
  SQLite (public domain), libjpeg-turbo 3.1.0 (IJG and BSD-3-Clause), libpng (libpng license), libwebp 1.4.0
  (BSD-3-Clause), zlib (zlib license), xxHash (BSD-2-Clause), cpp-httplib (MIT), TinyEXIF (BSD-2-Clause).
  The C++ runtime is the system's (libstdc++ of GCC 12 or newer).

lib/libheif.so.1 (LGPL-3.0): libheif 1.23.7, https://github.com/strukturag/libheif, with libde265 1.0.15 (LGPL-3.0,
  https://github.com/strukturag/libde265) and dav1d 1.3.0 (BSD-2-Clause, https://code.videolan.org/videolan/dav1d)
  built in, decoders only. It may be replaced by another build of libheif with the same interface. How it was built:
  tools/build_linux_release.sh, below; the sources are at the addresses above.

lib/libopenvino*, lib/libtbb*, lib/libhwloc.so.15: OpenVINO 2026.4.1 (Apache-2.0,
  https://github.com/openvinotoolkit/openvino), oneTBB (Apache-2.0) and hwloc (BSD-3-Clause); see licenses/.

lib/libonnxruntime*: ONNX Runtime 1.32.0 (MIT, https://github.com/microsoft/onnxruntime); see licenses/.
  The CUDA add-on (get-cuda.sh) adds its CUDA provider and downloads NVIDIA's CUDA runtime, cuBLAS, cuRAND and cuDNN
  libraries from their packages on PyPI into lib/cuda, under NVIDIA's own license terms (shown on PyPI).

models/clip: Chinese-CLIP ViT-B/16 (OFA-Sys/chinese-clip-vit-base-patch16, Apache-2.0,
  https://github.com/OFA-Sys/Chinese-CLIP), converted to OpenVINO's format with 8-bit weights (and, in the CUDA
  add-on, to ONNX with 16-bit weights).
models/face and models/person: face-detection-retail-0004, landmarks-regression-retail-0009,
  face-reidentification-retail-0095 and person-detection-0202 (Open
  Model Zoo, Apache-2.0, https://github.com/openvinotoolkit/open_model_zoo).
models/music (the journey film's music), all CC0 1.0 (public domain dedication), with where each says so:
  road.ogg, chill.ogg, balance.ogg: Komiku (Loyalty Freak Music), "The road we use to travel when we were kids",
  "Chill Out Theme", "Balance" (https://opengameart.org/content/the-road-we-use-to-travel-when-we-were-kids, /chill-out-theme,
  /balance-0); aria.ogg: J. S. Bach, Goldberg Variations, Aria da capo, played by Kimiko Ishizaka (Open Goldberg
  Variations, https://commons.wikimedia.org/wiki/File:Kimiko_Ishizaka_-_32_-_Aria_da_Capo_Fine.ogg). Re-encoded to Ogg Vorbis.
models/fonts (the posters' and the film's fonts), all under the SIL Open Font License 1.1, whose texts are beside them: Noto Serif SC,
  Noto Sans SC, Ma Shan Zheng, Zhi Mang Xing, ZCOOL XiaoWei, Long Cang, LXGW WenKai Lite, Bodoni Moda, Cormorant Garamond,
  Archivo, Anton, JetBrains Mono, Caveat; for Traditional Chinese Noto Serif TC, Noto Sans TC, LXGW WenKai TC, Cactus
  Classical Serif, Iansui; for Japanese Noto Serif JP, Noto Sans JP, Klee One, Yuji Boku, Yuji Syuku, Zen Antique, Yomogi. Cut to the characters needed, converted to WOFF2 and renamed by tools/make_fonts.py.
The page's Traditional Chinese is made with OpenCC's tables (Apache-2.0, https://github.com/BYVoid/OpenCC).
models/sounds: whoosh.ogg and pop.ogg from Kenney's Interface Sounds (https://kenney.nl/assets/interface-sounds), CC0 1.0. The others are made by
tools/make_sounds.py, CC0 1.0.
models/world.json (the map of the journey film): from Natural Earth 1:50m land, lakes and borders (public domain,
  https://www.naturalearthdata.com/), made by tools/make_world.py.
models/places.tsv and models/cities.tsv: from GeoNames (https://www.geonames.org/, CC BY 4.0), Chinese names converted to simplified
  characters with OpenCC's table (Apache-2.0); see licenses/GeoNames-CC-BY-4.0.txt.

ffmpeg and ffprobe are not included: get-ffmpeg.sh downloads an LGPL build (BtbN/FFmpeg-Builds) into ffmpeg/.

The license texts are in licenses/.

------------------------------------------------------------------------------------------------ build_linux_release.sh
$(cat "$ROOT/tools/build_linux_release.sh")
EOF
cp "$ROOT/tools/linux/README.txt" "$D/README.txt"
cp "$ROOT/tools/CLAUDE.md" "$D/CLAUDE.md"          # Claude Code: "@AGENTS.md"
cp "$ROOT/AGENTS.md" "$D/AGENTS.md"
mkdir -p "$D/.claude/skills" && cp -r "$ROOT"/.claude/skills/journey-{ending,opening} "$D/.claude/skills/"      # Claude Code, started in the folder, finds it there
cp "$D/LICENSE.txt" "$A/LICENSE.txt"

cd "$ROOT/dist"
for n in "$NAME" "$ADDON"; do
    tar --owner=0 --group=0 --sort=name -cf - "$n" | xz -T0 -6 > "$n.tar.xz"
    ls -la "$n.tar.xz"
    sha256sum "$n.tar.xz"
done
