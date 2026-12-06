#!/usr/bin/env bash
# build_linux_release.sh <stage> <out> — the Linux release build of kairophoto, in an Ubuntu 22.04 container (docker), so
# that the program runs on glibc 2.35 and newer (Ubuntu 22.04+, Debian 12+). Needs docker; no root on the host.
#
#   <stage>/openvino     OpenVINO's C headers (include/) and libraries (lib/intel64/, with a libopenvino_c.so link)
#   <stage>/onnxruntime  ONNX Runtime's GPU build: include/ and lib/ (libonnxruntime.so, its providers)
#   <out>                written: heif/ (libheif.so, decoders only), build/ (kairophoto, kp_tests)
#
# Inside the container, from source: libjpeg-turbo 3.1.0 (the tj3 API; static), libwebp 1.4.0 (with sharpyuv; static),
# and libheif 1.23.7 as a shared library (LGPL-3.0: kept replaceable) with libde265 1.0.15 (LGPL-3.0, HEIC) and dav1d
# 1.3.0 (BSD-2, AVIF) built in, decoders only, no plugins. SQLite, libpng and zlib: Ubuntu's static libraries.
set -euo pipefail
if [ "${1:-}" != "--inside" ]; then
    STAGE=$(cd "${1:?stage folder}" && pwd)
    OUT=$(mkdir -p "${2:?out folder}" && cd "$2" && pwd)
    SRC=$(cd "$(dirname "$0")/.." && pwd)
    exec docker run --rm -e HOST_UID="$(id -u):$(id -g)" -v "$SRC:/src:ro" -v "$STAGE:/stage:ro" -v "$OUT:/out" ubuntu:22.04 \
        bash /src/tools/build_linux_release.sh --inside
fi

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends g++-12 make cmake nasm meson ninja-build pkg-config curl ca-certificates \
    libsqlite3-dev libpng-dev zlib1g-dev libxxhash-dev file >/dev/null
export CC=gcc-12 CXX=g++-12
W=/tmp/work
mkdir -p "$W"
cd "$W"
get() { curl -fsSL -o "$1" "$2"; tar xzf "$1"; }
COMMON=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_INSTALL_PREFIX=/usr/local -DCMAKE_INSTALL_LIBDIR=lib)

get ljt.tgz https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.1.0/libjpeg-turbo-3.1.0.tar.gz
cmake -S libjpeg-turbo-3.1.0 -B b-ljt "${COMMON[@]}" -DENABLE_SHARED=OFF >/dev/null
cmake --build b-ljt >/dev/null && cmake --install b-ljt >/dev/null

get webp.tgz https://github.com/webmproject/libwebp/archive/refs/tags/v1.4.0.tar.gz
cmake -S libwebp-1.4.0 -B b-webp "${COMMON[@]}" -DBUILD_SHARED_LIBS=OFF -DWEBP_BUILD_ANIM_UTILS=OFF -DWEBP_BUILD_CWEBP=OFF \
    -DWEBP_BUILD_DWEBP=OFF -DWEBP_BUILD_GIF2WEBP=OFF -DWEBP_BUILD_IMG2WEBP=OFF -DWEBP_BUILD_VWEBP=OFF -DWEBP_BUILD_WEBPINFO=OFF \
    -DWEBP_BUILD_WEBPMUX=OFF -DWEBP_BUILD_EXTRAS=OFF >/dev/null
cmake --build b-webp >/dev/null && cmake --install b-webp >/dev/null

get de265.tgz https://github.com/strukturag/libde265/releases/download/v1.0.15/libde265-1.0.15.tar.gz
cmake -S libde265-1.0.15 -B b-de265 "${COMMON[@]}" -DBUILD_SHARED_LIBS=OFF -DENABLE_SDL=OFF -DENABLE_DECODER=OFF -DENABLE_ENCODER=OFF >/dev/null
cmake --build b-de265 >/dev/null && cmake --install b-de265 >/dev/null

get dav1d.tgz https://github.com/videolan/dav1d/archive/refs/tags/1.3.0.tar.gz
meson setup b-dav1d dav1d-1.3.0 --buildtype=release --default-library=static -Db_staticpic=true -Denable_tools=false \
    -Denable_tests=false --prefix=/usr/local --libdir=lib >/dev/null
ninja -C b-dav1d install >/dev/null

get heif.tgz https://github.com/strukturag/libheif/releases/download/v1.23.7/libheif-1.23.7.tar.gz
cmake -S libheif-1.23.7 -B b-heif -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON -DCMAKE_INSTALL_PREFIX=/out/heif \
    -DCMAKE_INSTALL_LIBDIR=lib -DWITH_LIBDE265=ON -DWITH_LIBDE265_PLUGIN=OFF -DWITH_DAV1D=ON -DWITH_DAV1D_PLUGIN=OFF \
    -DWITH_X265=OFF -DWITH_KVAZAAR=OFF -DWITH_X264=OFF -DWITH_OpenH264_DECODER=OFF -DWITH_VVDEC=OFF -DWITH_VVENC=OFF \
    -DWITH_UVG266=OFF -DWITH_AOM_DECODER=OFF -DWITH_AOM_ENCODER=OFF -DWITH_SvtEnc=OFF -DWITH_RAV1E=OFF \
    -DWITH_JPEG_DECODER=OFF -DWITH_JPEG_ENCODER=OFF -DWITH_OpenJPEG_ENCODER=OFF -DWITH_OpenJPEG_DECODER=OFF -DWITH_FFMPEG_DECODER=OFF \
    -DWITH_OPENJPH_ENCODER=OFF -DWITH_LIBSHARPYUV=OFF -DENABLE_PLUGIN_LOADING=OFF -DWITH_EXAMPLES=OFF -DBUILD_DOCUMENTATION=OFF -DWITH_GDK_PIXBUF=OFF -DBUILD_TESTING=OFF \
    -DLIBDE265_INCLUDE_DIR=/usr/local/include -DLIBDE265_LIBRARY=/usr/local/lib/libde265.a \
    -DDAV1D_INCLUDE_DIR=/usr/local/include -DDAV1D_LIBRARY=/usr/local/lib/libdav1d.a \
    "-DCMAKE_C_FLAGS=-DLIBDE265_STATIC_BUILD" "-DCMAKE_CXX_FLAGS=-DLIBDE265_STATIC_BUILD" \
    "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,--exclude-libs,ALL -lpthread -ldl -lm" >/dev/null
cmake --build b-heif >/dev/null && cmake --install b-heif >/dev/null
echo "libheif needs: $(readelf -d /out/heif/lib/libheif.so | grep NEEDED | grep -o '\[.*\]' | tr -d '[]' | tr '\n' ' ')"

cmake -S /src -B /out/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DKAIROPHOTO_STATIC=ON -DKAIROPHOTO_HEIF_DIR=/out/heif \
    -DKAIROPHOTO_OPENVINO_DIR=/stage/openvino -DKAIROPHOTO_ONNXRUNTIME_DIR=/stage/onnxruntime >/dev/null
cmake --build /out/build
echo "kairophoto needs: $(readelf -d /out/build/kairophoto | grep -E 'NEEDED|RUNPATH' | grep -o '\[.*\]' | tr -d '[]' | tr '\n' ' ')"
echo "newest glibc symbol: $(objdump -T /out/build/kairophoto | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1), libstdc++: $(objdump -T /out/build/kairophoto /out/heif/lib/libheif.so | grep -o 'GLIBCXX_[0-9.]*' | sort -Vu | tail -1)"
# the licenses of what goes into the package (source trees and Ubuntu's copyright files)
L=/out/licenses
mkdir -p "$L"
cp libheif-1.23.7/COPYING "$L/libheif-LGPL-3.0.txt"
cp libde265-1.0.15/COPYING "$L/libde265-LGPL-3.0.txt"
cp dav1d-1.3.0/COPYING "$L/dav1d-BSD-2-Clause.txt"
cp libjpeg-turbo-3.1.0/README.ijg "$L/libjpeg-turbo-README.ijg.txt"
cp libjpeg-turbo-3.1.0/LICENSE.md "$L/libjpeg-turbo-LICENSE.md"
cp libwebp-1.4.0/COPYING "$L/libwebp-BSD.txt"
cp /usr/share/doc/libpng-dev/copyright "$L/libpng.txt"
cp /usr/share/doc/zlib1g-dev/copyright "$L/zlib.txt"
cp /usr/share/doc/libxxhash-dev/copyright "$L/xxhash-BSD-2-Clause.txt"
cp /usr/share/doc/libsqlite3-dev/copyright "$L/SQLite-public-domain.txt"
chown -R "$HOST_UID" /out
