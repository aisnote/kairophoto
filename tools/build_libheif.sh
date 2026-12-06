#!/usr/bin/env bash
# build_libheif.sh <work folder> <install folder> — the libheif.dll kairophoto ships (MSYS2 UCRT64 shell).
#
# libheif 1.23.7 (LGPL-3.0; 1.17 cannot read the HDR photos of iOS 18 and later, whose gain map is a tmap item), decoders
# only: libde265 1.0.15 (LGPL-3.0, HEIC) and dav1d 1.3.0 (BSD-2, AVIF), both built in from MSYS2's static libraries; no
# encoders (MSYS2's own libheif links x265, which is GPL), no plugins. The DLL needs nothing but Windows (the C++ runtime
# and winpthreads are linked in). It stays a DLL so that it can be replaced, as the LGPL asks. Its exports: libheif's
# own functions only (those it marks dllexport, not the C++ runtime's, which the program has too).
set -euo pipefail
WORK=${1:?work folder}
PREFIX=${2:?install folder}
V=1.23.7
mkdir -p "$WORK"
cd "$WORK"
[ -d libheif-$V ] || { curl -fsSL -o libheif-$V.tar.gz https://github.com/strukturag/libheif/releases/download/v$V/libheif-$V.tar.gz; tar xzf libheif-$V.tar.gz; }
L=/ucrt64/lib
cmake -S libheif-$V -B build-heif -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DWITH_LIBDE265=ON -DWITH_LIBDE265_PLUGIN=OFF -DWITH_DAV1D=ON -DWITH_DAV1D_PLUGIN=OFF \
  -DWITH_X265=OFF -DWITH_KVAZAAR=OFF -DWITH_X264=OFF -DWITH_OpenH264_DECODER=OFF -DWITH_VVDEC=OFF -DWITH_VVENC=OFF -DWITH_UVG266=OFF -DWITH_AOM_DECODER=OFF -DWITH_AOM_ENCODER=OFF -DWITH_SvtEnc=OFF -DWITH_RAV1E=OFF \
  -DWITH_JPEG_DECODER=OFF -DWITH_JPEG_ENCODER=OFF -DWITH_OpenJPEG_ENCODER=OFF -DWITH_OpenJPEG_DECODER=OFF -DWITH_FFMPEG_DECODER=OFF -DWITH_OPENJPH_ENCODER=OFF \
  -DWITH_LIBSHARPYUV=OFF -DENABLE_PLUGIN_LOADING=OFF -DWITH_EXAMPLES=OFF -DBUILD_DOCUMENTATION=OFF -DWITH_GDK_PIXBUF=OFF -DBUILD_TESTING=OFF \
  -DLIBDE265_LIBRARY=$L/libde265.a -DDAV1D_LIBRARY=$L/libdav1d.a \
  "-DCMAKE_C_FLAGS=-DLIBDE265_STATIC_BUILD" "-DCMAKE_CXX_FLAGS=-DLIBDE265_STATIC_BUILD" \
  "-DCMAKE_SHARED_LINKER_FLAGS=-static -static-libgcc -static-libstdc++ -Wl,--exclude-libs,ALL"
cmake --build build-heif
cmake --install build-heif
objdump -p "$PREFIX/bin/libheif.dll" | grep "DLL Name"
