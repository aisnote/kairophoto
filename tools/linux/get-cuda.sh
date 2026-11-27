#!/bin/sh
# get-cuda.sh — NVIDIA graphics for kairophoto's AI (about 15x the CPU): needs an NVIDIA card and its driver (CUDA 13:
# driver 580 or newer). Downloads, into this folder, without root:
#   - kairophoto's CUDA add-on (ONNX Runtime's CUDA provider and the image model for it), from the KairoPhoto release;
#   - NVIDIA's CUDA 13 runtime, cuBLAS, cuRAND and cuDNN 9 libraries, from their packages on PyPI, into lib/cuda.
# About 2 GB on disk. Already have CUDA 13 and cuDNN 9 installed system-wide? Run it with --addon-only.
# Then `./kairophoto doctor` says whether the GPU is used; the AI uses it by itself (or: kairophoto config device CUDA).
set -eu
# curl, else wget (a desktop Ubuntu has wget only)
dl() { if command -v curl >/dev/null; then curl -fL --progress-bar -o "$1" "$2"; else wget -q --show-progress -O "$1" "$2"; fi; }
HERE=$(cd "$(dirname "$0")" && pwd)
ADDON_URL=${KAIROPHOTO_ADDON_URL:-@ADDON_URL@}      # the variable: a mirror, or a local test
PACKAGES="nvidia-cuda-runtime==@CUDART@ nvidia-cublas==@CUBLAS@ nvidia-curand==@CURAND@ nvidia-cudnn-cu13==@CUDNN@"
command -v python3 >/dev/null || { echo "python3 is needed (to read the package index and unzip)"; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
echo "downloading $ADDON_URL"
dl "$TMP/addon.tar.xz" "$ADDON_URL"
tar -xJf "$TMP/addon.tar.xz" -C "$HERE" --strip-components=1
[ "${1:-}" = "--addon-only" ] && { echo "done: the CUDA add-on is in place; CUDA 13 and cuDNN 9 come from your system"; exit 0; }
mkdir -p "$HERE/lib/cuda"
for p in $PACKAGES; do
    name=${p%%==*}; version=${p#*==}
    url=$(python3 -c "import json,sys,urllib.request
d=json.load(urllib.request.urlopen('https://pypi.org/pypi/%s/%s/json' % (sys.argv[1], sys.argv[2])))
print([f['url'] for f in d['urls'] if f['filename'].endswith('.whl') and 'x86_64' in f['filename']][0])" "$name" "$version")
    echo "downloading $name $version"
    dl "$TMP/p.whl" "$url"
    # only the libraries, side by side in lib/cuda (they find each other there: their rpath is $ORIGIN)
    python3 -c "import sys,zipfile,os
z=zipfile.ZipFile(sys.argv[1])
for n in z.namelist():
    b=os.path.basename(n)
    if '/lib/' in n and '.so' in b:
        open(os.path.join(sys.argv[2], b),'wb').write(z.read(n))" "$TMP/p.whl" "$HERE/lib/cuda"
    rm -f "$TMP/p.whl"
done
echo "done: $(ls "$HERE/lib/cuda" | wc -l) libraries in $HERE/lib/cuda. Check with: $HERE/kairophoto doctor"
