#!/bin/sh
# get-ffmpeg.sh — puts ffmpeg and ffprobe (an LGPL build, BtbN/FFmpeg-Builds) in the ffmpeg folder next to kairophoto.
# kairophoto needs them for videos (and gif, bmp, tiff); photos do without. Or install your distribution's ffmpeg.
set -eu
# curl, else wget (a desktop Ubuntu has wget only)
dl() { if command -v curl >/dev/null; then curl -fL --progress-bar -o "$1" "$2"; else wget -q --show-progress -O "$1" "$2"; fi; }
HERE=$(cd "$(dirname "$0")" && pwd)
URL=https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-n8.1-latest-linux64-lgpl-8.1.tar.xz
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
echo "downloading $URL"
dl "$TMP/ffmpeg.tar.xz" "$URL"
tar -xJf "$TMP/ffmpeg.tar.xz" -C "$TMP"
mkdir -p "$HERE/ffmpeg"
for exe in ffmpeg ffprobe; do cp "$(find "$TMP" -type f -name "$exe" | head -n 1)" "$HERE/ffmpeg/$exe"; chmod +x "$HERE/ffmpeg/$exe"; done
echo "ffmpeg is in $HERE/ffmpeg"
