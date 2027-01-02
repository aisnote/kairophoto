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
mkdir -p "$OUT/models/clip" "$OUT/models/face" "$OUT/models/person" "$OUT/licenses"

cp "$BUILD/kairophoto.exe" "$OUT/"
strip "$OUT/kairophoto.exe"
cp "$HEIF/bin/libheif.dll" "$OUT/"
R="$OPENVINO/bin/intel64/Release"
for d in openvino_c openvino openvino_intel_cpu_plugin openvino_intel_gpu_plugin openvino_auto_plugin openvino_ir_frontend; do cp "$R/$d.dll" "$OUT/"; done
for d in tbb12 tbbbind_2_5 tbbmalloc; do cp "$OPENVINO/3rdparty/tbb/bin/$d.dll" "$OUT/"; done
cp "$MODELS"/clip/{image.xml,image.bin,text.xml,text.bin,vocab.txt} "$OUT/models/clip/"
for m in face-detection-retail-0004 landmarks-regression-retail-0009 face-reidentification-retail-0095; do cp "$MODELS/face/$m".{xml,bin} "$OUT/models/face/"; done
cp "$MODELS/person/person-detection-0202".{xml,bin} "$OUT/models/person/"
mkdir -p "$OUT/models/music" "$OUT/models/sounds"
cp "$MODELS"/music/{music.tsv,road.ogg,aria.ogg,chill.ogg,balance.ogg} "$OUT/models/music/"
cp "$MODELS"/sounds/{whoosh.ogg,pop.ogg,open-globe.ogg,open-twist.ogg,flip.ogg,close.ogg} "$OUT/models/sounds/"
mkdir -p "$OUT/models/fonts"
cp "$MODELS"/fonts/*.woff2 "$MODELS"/fonts/OFL-*.txt "$OUT/models/fonts/"
cp "$MODELS/places.tsv" "$MODELS/cities.tsv" "$MODELS/world.json" "$OUT/models/"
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

{
  echo "KairoPhoto $V for Windows (64-bit). Copyright (C) 2026 aisnote. The source code: https://github.com/aisnote/kairophoto"
  echo "Licensed under the GNU Affero General Public License version 3 (below). A commercial licence (use without the"
  echo "AGPL's conditions, e.g. in closed-source products or services) is available: https://github.com/aisnote/kairophoto/issues"
  echo "The third-party components inside it, and their licenses, are listed in THIRD_PARTY_NOTICES.txt."
  echo
  cat "$ROOT/LICENSE"
} > "$OUT/LICENSE.txt"
cat > "$OUT/THIRD_PARTY_NOTICES.txt" <<EOF
Third-party software in KairoPhoto $V for Windows
=================================================

Linked into kairophoto.exe:
  SQLite (public domain), libjpeg-turbo (IJG and BSD-3-Clause), libpng (libpng license), libwebp (BSD-3-Clause),
  zlib (zlib license), cpp-httplib (MIT), TinyEXIF (BSD-2-Clause), the GCC runtime (GPL-3.0 with the GCC Runtime
  Library Exception), winpthreads (MIT and BSD-3-Clause).

libheif.dll (LGPL-3.0): libheif 1.23.7, https://github.com/strukturag/libheif, with libde265 1.0.15 (LGPL-3.0,
  https://github.com/strukturag/libde265) and dav1d 1.3.0 (BSD-2-Clause, https://code.videolan.org/videolan/dav1d)
  built in, decoders only. It may be replaced by another build of libheif with the same interface. How it was built:
  tools/build_libheif.sh, below; the sources are at the addresses above.

openvino*.dll, tbb*.dll: OpenVINO 2026.4.1 (Apache-2.0, https://github.com/openvinotoolkit/openvino) and oneTBB
  (Apache-2.0); see licenses/OpenVINO-Apache-2.0.txt and licenses/oneTBB-third-party-programs.txt.

models/clip: Chinese-CLIP ViT-B/16 (OFA-Sys/chinese-clip-vit-base-patch16, Apache-2.0,
  https://github.com/OFA-Sys/Chinese-CLIP), converted to OpenVINO's format with 8-bit weights.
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

ffmpeg.exe and ffprobe.exe are not included: get-ffmpeg.ps1 downloads an LGPL build (BtbN/FFmpeg-Builds) into ffmpeg\.

The license texts are in licenses\.

----------------------------------------------------------------------------------------------------- build_libheif.sh
$(cat "$ROOT/tools/build_libheif.sh")
EOF
# the read-me (English and Chinese), and what Claude Code (and other coding agents) read when started in the folder
cp "$ROOT/tools/README.txt" "$OUT/README.txt"
cp "$ROOT/tools/CLAUDE.md" "$OUT/CLAUDE.md"          # Claude Code: "@AGENTS.md"
cp "$ROOT/AGENTS.md" "$OUT/AGENTS.md"
mkdir -p "$OUT/.claude/skills" && cp -r "$ROOT"/.claude/skills/journey-{ending,opening} "$OUT/.claude/skills/"      # Claude Code, started in the folder, finds it there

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
