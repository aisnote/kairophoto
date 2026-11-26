#!/usr/bin/env bash
# package.sh <version> — dist/kairophoto-win64-<version>.zip (MSYS2 UCRT64 shell), from:
#   BUILD       the release build (cmake -DKAIROPHOTO_STATIC=ON -DKAIROPHOTO_HEIF_DIR=... -DKAIROPHOTO_OPENVINO_DIR=...)
#   OPENVINO    OpenVINO's runtime folder (the windows_vc_mt archive: no Visual C++ runtime needed)
#   MODELS      the models folder (tools/export_models.py, tools/make_places.py)
#   HEIF        the libheif install (tools/build_libheif.sh)
set -euo pipefail
V=${1:?version, like v0.1.0}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD=${BUILD:-$ROOT/build-release}
: "${OPENVINO:?}" "${MODELS:?}" "${HEIF:?}"
NAME=kairophoto-win64-$V
OUT=$ROOT/dist/$NAME
rm -rf "$OUT"
mkdir -p "$OUT/models/clip" "$OUT/models/face" "$OUT/licenses"

cp "$BUILD/kairophoto.exe" "$OUT/"
strip "$OUT/kairophoto.exe"
cp "$HEIF/bin/libheif.dll" "$OUT/"
R="$OPENVINO/bin/intel64/Release"
for d in openvino_c openvino openvino_intel_cpu_plugin openvino_intel_gpu_plugin openvino_auto_plugin openvino_ir_frontend; do cp "$R/$d.dll" "$OUT/"; done
for d in tbb12 tbbbind_2_5 tbbmalloc; do cp "$OPENVINO/3rdparty/tbb/bin/$d.dll" "$OUT/"; done
cp "$MODELS"/clip/{image.xml,image.bin,text.xml,text.bin,vocab.txt} "$OUT/models/clip/"
for m in face-detection-retail-0004 landmarks-regression-retail-0009 face-reidentification-retail-0095; do cp "$MODELS/face/$m".{xml,bin} "$OUT/models/face/"; done
cp "$MODELS/places.tsv" "$OUT/models/"
cp "$ROOT/tools/get-ffmpeg.ps1" "$OUT/"

# licenses of what is inside
LIC=${LIC:-/ucrt64/share/licenses}
cp "$OPENVINO/../docs/licensing/LICENSE" "$OUT/licenses/OpenVINO-Apache-2.0.txt"
cp "$OPENVINO/../docs/licensing/onetbb_third-party-programs.txt" "$OUT/licenses/oneTBB-third-party-programs.txt"
cp "$LIC/libheif/COPYING" "$OUT/licenses/libheif-LGPL-3.0.txt"
cp "$LIC/libde265/COPYING" "$OUT/licenses/libde265-LGPL-3.0.txt"
cp "$LIC/dav1d/COPYING" "$OUT/licenses/dav1d-BSD-2-Clause.txt"
cp "$LIC/libjpeg-turbo/README.ijg" "$OUT/licenses/libjpeg-turbo-README.ijg.txt"
cp "$LIC/libjpeg-turbo/README.md" "$OUT/licenses/libjpeg-turbo-README.md"
cp "$LIC/libpng/LICENSE" "$OUT/licenses/libpng.txt"
cp "$LIC/libwebp/COPYING" "$OUT/licenses/libwebp-BSD.txt"
cp "$LIC/zlib/LICENSE" "$OUT/licenses/zlib.txt"
cp "$LIC/winpthreads/COPYING" "$OUT/licenses/winpthreads.txt"
cp "$LIC/gcc-libs/COPYING.RUNTIME" "$OUT/licenses/GCC-runtime-library-exception.txt"
cp "$ROOT/third_party/LICENSE.httplib" "$OUT/licenses/cpp-httplib-MIT.txt"
sed -n '1,/\*\//p' "$ROOT/third_party/TinyEXIF.h" > "$OUT/licenses/TinyEXIF-BSD-2-Clause.txt"
cp "$OPENVINO/../docs/licensing/Apache_license.txt" "$OUT/licenses/Apache-2.0.txt"
cat > "$OUT/licenses/GeoNames-CC-BY-4.0.txt" <<'EOF'
models/places.tsv is made from GeoNames data (cities1000, admin1CodesASCII, countryInfo; https://www.geonames.org/),
licensed under the Creative Commons Attribution 4.0 License (https://creativecommons.org/licenses/by/4.0/). Changes:
only the name, a Chinese name, the state, the country and the position of each place are kept; Chinese names are
written in simplified characters with OpenCC's character table (Apache-2.0, https://github.com/BYVoid/OpenCC).
The data is provided "as is" without warranty or any representation of accuracy, timeliness or completeness.
EOF

cat > "$OUT/LICENSE.txt" <<EOF
KairoPhoto $V for Windows (64-bit) - binary distribution
Copyright (c) 2026 the KairoPhoto authors. All rights reserved.

You may use this program. No source code of KairoPhoto is provided. It comes with no warranty of any kind.
The third-party components inside it, and their licenses, are listed in THIRD_PARTY_NOTICES.txt.
EOF
cat > "$OUT/THIRD_PARTY_NOTICES.txt" <<EOF
Third-party software in KairoPhoto $V for Windows
=================================================

Linked into kairophoto.exe:
  SQLite (public domain), libjpeg-turbo (IJG and BSD-3-Clause), libpng (libpng license), libwebp (BSD-3-Clause),
  zlib (zlib license), cpp-httplib (MIT), TinyEXIF (BSD-2-Clause), the GCC runtime (GPL-3.0 with the GCC Runtime
  Library Exception), winpthreads (MIT and BSD-3-Clause).

libheif.dll (LGPL-3.0): libheif 1.17.6, https://github.com/strukturag/libheif, with libde265 1.0.15 (LGPL-3.0,
  https://github.com/strukturag/libde265) and dav1d 1.3.0 (BSD-2-Clause, https://code.videolan.org/videolan/dav1d)
  built in, decoders only. It may be replaced by another build of libheif with the same interface. How it was built:
  tools/build_libheif.sh, below; the sources are at the addresses above.

openvino*.dll, tbb*.dll: OpenVINO 2026.4.1 (Apache-2.0, https://github.com/openvinotoolkit/openvino) and oneTBB
  (Apache-2.0); see licenses/OpenVINO-Apache-2.0.txt and licenses/oneTBB-third-party-programs.txt.

models/clip: Chinese-CLIP ViT-B/16 (OFA-Sys/chinese-clip-vit-base-patch16, Apache-2.0,
  https://github.com/OFA-Sys/Chinese-CLIP), converted to OpenVINO's format with 8-bit weights.
models/face: face-detection-retail-0004, landmarks-regression-retail-0009 and face-reidentification-retail-0095 (Open
  Model Zoo, Apache-2.0, https://github.com/openvinotoolkit/open_model_zoo).
models/places.tsv: from GeoNames (https://www.geonames.org/, CC BY 4.0), Chinese names converted to simplified
  characters with OpenCC's table (Apache-2.0); see licenses/GeoNames-CC-BY-4.0.txt.

ffmpeg.exe and ffprobe.exe are not included: get-ffmpeg.ps1 downloads an LGPL build (BtbN/FFmpeg-Builds) into ffmpeg\.

The license texts are in licenses\.

----------------------------------------------------------------------------------------------------- build_libheif.sh
$(cat "$ROOT/tools/build_libheif.sh")
EOF
cat > "$OUT/README.txt" <<'EOF'
KairoPhoto - 照片和视频的目录库：找出重复照片、截图、自拍、模糊照片，按人物、风景、文档、美食分类，按画面内容搜索，
按人脸把照片归到每个人，按拍摄地点（离线）和事件整理，在内网网页上浏览、把不要的移到回收站目录（可以恢复）。
原始文件不会被修改。

开始：
  1. 解压到任意目录（例如 C:\KairoPhoto），在这个目录打开终端。
  2. 需要处理视频的话，运行一次：powershell -NoProfile -ExecutionPolicy Bypass -File get-ffmpeg.ps1
  3. kairophoto config trash D:\PhotoTrash        设置回收站目录（删除功能需要）
  4. kairophoto scan D:\Photos                     扫描（之后再扫只处理新增和改动的文件；Ctrl+C 可中断）
  5. kairophoto serve                              启动网页，用打印出的地址在内网任意设备打开
  6. kairophoto --help                             所有命令；每个命令都支持 --json

目录库在 %LOCALAPPDATA%\KairoPhoto（可用 --data 指定）。kairophoto doctor 检查一切是否就绪。
AI（人物、人脸、风景、搜索）用 CPU；有 Intel 显卡时可以 kairophoto config device GPU。
  kairophoto people                 人物（同一个人的照片）；kairophoto people name <编号> <名字> 命名
  kairophoto events                 事件（同一时间段、同一地点拍的）
  kairophoto places                 拍摄地点
EOF

# the zip: forward slashes inside (Compress-Archive would write backslashes)
mkdir -p "$ROOT/dist"
rm -f "$ROOT/dist/$NAME.zip"
python - "$ROOT/dist" "$NAME" <<'PY'
import os, sys, zipfile
dist, name = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(os.path.join(dist, name + ".zip"), "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    for root, dirs, files in os.walk(os.path.join(dist, name)):
        dirs.sort()
        for f in sorted(files):
            p = os.path.join(root, f)
            z.write(p, os.path.relpath(p, dist).replace(os.sep, "/"))
PY
ls -la "$ROOT/dist/$NAME.zip"
sha256sum "$ROOT/dist/$NAME.zip"
