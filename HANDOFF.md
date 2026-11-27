# Handoff: KairoPhoto, kairocopy (from the Windows Xeon PC to the 5090 machine), 2026-11-26

The user writes in Chinese; answer in Chinese. They like a plan first for new things, short status lines while working,
and real measurements over claims.

## Rules the user set

- **KairoPhoto source stays private** (aisnote/kairophoto). Only the page and the installers are public
  (aisnote/kairophoto-app). Same for kairo/moviecpp: never publish its source or the fast browser / Chromium patch.
- No personal data in anything public: no username, local paths, real photos or the user's real numbers in screenshots,
  pages or commits. Demo screenshots use generated photos (see "Demo pictures").
- kairo code: platform code in separate files, no `#if` in shared code.
- Commit messages end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`; push only to the user's repos.
- Push over HTTPS with gh as the credential helper (the SSH key belongs to another account):
  `git -c credential.helper= -c "credential.helper=!gh auth git-credential" push -q origin main`

## Repositories

| repo | visibility | what |
|---|---|---|
| aisnote/kairophoto | private | KairoPhoto source (C++20, MSYS2 UCRT64), releases v0.1.0 … v0.3.1 |
| aisnote/kairophoto-app | public | the page https://aisnote.github.io/kairophoto-app/ (index.html, img/, zh/en) and public releases (v0.3.1) |
| aisnote/kairocopy | public, MIT | fast resumable copy tool (Win32 GUI + CLI), releases v0.1.0, v0.1.1 |

## KairoPhoto: where it stands (v0.3.1)

Photo/video catalogue for Windows: scan (xxh3, pHash/dHash, sharpness, EXIF, HEIC, ffmpeg for video), duplicate groups
with the best kept and deletion suggestions, AI (OpenVINO C API: Chinese-CLIP ViT-B/16 INT8 for labels and search,
face-detection-retail-0004, landmarks-regression-retail-0009 + face-reidentification-retail-0095 for persons), offline
places (GeoNames → models/places.tsv), events, a web server (cpp-httplib) with a phone-first page:
virtual grid, Google-Photos-style fast scroll (timeline per month, years on the track, tiny 32 px previews made in the
background and kept in the DB, fade-in), collapsible filters, 48 px check targets, selection bar at the bottom, viewer
bar, zh/en (T(zh, en) in src/web/index.html). Lomorage libraries: Photos\preview skipped. CLI with --json for agents;
the package ships CLAUDE.md + AGENTS.md so Claude Code started in the folder knows the rules (dry run before trash).

Measured on the Xeon E5-1650 v4 (6 cores, no VNNI): scan 100+ files/s (disk-bound), AI ~8–10 pictures/s on CPU
(CLIP image encoder is the cost), faces ~135/s on small images, regroup 1 s and query 0.15 s at 100k rows.

Measured on Linux, Ryzen 9 9900X3D (12 cores / 24 threads) + RTX 5090, 4,811 generated demo photos (2026-11-26):

| | CLIP image encoder (kp_tests --clip, 24 threads) | `kairophoto ai` end to end (thumb, faces, CLIP, labels) |
|---|---|---|
| CPU, OpenVINO 2026.4.1, INT8 IR | 166 pictures/s | 153 pictures/s (31 s) |
| CUDA, ONNX Runtime 1.32.0, FP16 ONNX | 2,913 pictures/s (48 threads: 3,611) | 1,340 pictures/s (3.6 s) |

Accuracy against the torch FP32 reference: image cosine 0.9933 (CPU INT8) / 0.9931 (CUDA FP16); same flags and category
for 98.1% of the files, the rest synthetic landscapes at the landscape threshold (label scores differ by 0.014 median).
On CUDA the end-to-end pass is now bound by the CPU side (thumb decode, CLIP preprocessing, face detector on OpenVINO).

### Ideas not done (ask the user before starting)
- NVIDIA on Windows: the ONNX Runtime backend (src/ai/net_onnxruntime.cpp) is built and measured on Linux only; Windows
  needs ORT's win-x64 GPU package and CUDA 13 + cuDNN 9 DLLs beside the program (large: ~1 GB). TensorRT (FP16/INT8
  engines) could add more on the GPU, but the CPU side is the limit now.
- Real phone screenshots of Remote Control for the page; event cards' places come from files.place
  (zh) with places_en added by the server.

## kairocopy (v0.1.1, public, MIT)

Two-pane Win32 copier (F3 analyse, F5 copy), CopyFile2 to `.kcpart` then rename, manifest at `<drive>\.kairocopy\
manifest.db`, classes for target files left by other tools (incomplete / same content / conflict / robocopy 1980 mark),
resume prompt at start. Measured to a USB HDD: 40 MB/s large files (robocopy 41), 5004 mixed files 110 s (robocopy 135).
Not done: F6 move, F8 delete, VSS for files in use.

## Build environment (Windows)

- MSYS2 UCRT64: gcc 13.2, cmake, ninja, sqlite3, libjpeg-turbo, libpng, libwebp, xxhash; `export PATH=/c/msys64/ucrt64/bin:$PATH`.
- kp-deps (not in git, next to the repos):
  - OpenVINO 2026.4.1 Windows archive (`openvino/ov/runtime`; `openvino_mt/ov/runtime` = the vc_mt archive for releases).
  - models: clip/ (image, text, vocab), face/ (3 OMZ models), places.tsv. The quickest way to get them on a new
    machine: unzip the public v0.3.1 release and take its `models/` folder. To make them again: tools/export_models.py
    (torch CPU, transformers, openvino, nncf; import torch before openvino), tools/make_places.py (GeoNames
    cities1000.zip, admin1CodesASCII.txt, countryInfo.txt + OpenCC TSCharacters.txt).
  - libheif decoder-only DLL: tools/build_libheif.sh (LGPL; no x265).
- Dev build: `cmake -S . -B build -G Ninja -DKAIROPHOTO_OPENVINO_DIR=<openvino>/runtime`; tests `build/kp_tests.exe`,
  `--bench 100000`, `--clip <models>`.
- Release: `cmake -S . -B build-release -G Ninja -DKAIROPHOTO_STATIC=ON -DKAIROPHOTO_HEIF_DIR=<libheif> -DKAIROPHOTO_OPENVINO_DIR=<openvino_mt>/runtime`,
  then `OPENVINO=… MODELS=… HEIF=… LIC=/c/msys64/ucrt64/share/licenses bash tools/package.sh v0.3.x`.
  Test the zip with a PATH of Windows folders only before releasing; upload to both repos (private and -app).

## Build environment (Linux)

- Ubuntu 24.04, gcc 13, cmake; no root needed. The -dev packages (libsqlite3, libpng, libwebp, libsharpyuv, libheif,
  libxxhash, zlib) unpacked with `apt-get download` + `dpkg -x` into a sysroot folder (their .so links repointed to
  /usr/lib/x86_64-linux-gnu); libjpeg-turbo 3.1 built from source (Ubuntu's 2.1 lacks the tj3 API; needs nasm).
- `cmake -S . -B build-linux -G "Unix Makefiles" -DKAIROPHOTO_SYSROOT=<sysroot> -DKAIROPHOTO_OPENVINO_DIR=<ov>
  -DKAIROPHOTO_ONNXRUNTIME_DIR=<ort>`; `<ov>` = include/ (the C headers of the release tag) + lib/intel64 (the libs of
  the `openvino` pip wheel, plus a libopenvino_c.so link); `<ort>` = include/ + lib/ of the NuGet package
  Microsoft.ML.OnnxRuntime.Gpu.Linux (CUDA 13; add a libonnxruntime.so.1 link). The build sets their rpath.
- Run on CUDA: LD_LIBRARY_PATH with CUDA 13's lib (/usr/local/cuda/targets/x86_64-linux/lib) and cuDNN 9 for CUDA 13
  (pip nvidia-cudnn-cu13); models with clip/image.onnx (`tools/export_models.py <models> --onnx-only`, which also
  writes the reference); `kp_tests --clip <models> CUDA`, `kairophoto ai --device CUDA` or `config device CUDA`.
- Without a usable GPU (no NVIDIA card or driver, CUDA 13 / cuDNN 9 libraries missing, the CUDA provider library left
  out) device CUDA falls back to OpenVINO on the CPU: each model is opened and run once on zeros at load, a failure
  switches that model and all later ones of the process to the CPU, and `ai` / `doctor` say so in plain words
  ("no NVIDIA graphics card found", "cuDNN 9 for CUDA 13 not found (libcudnn.so.9)"). Tested all four on this machine
  (CUDA_VISIBLE_DEVICES=, no LD_LIBRARY_PATH, provider .so hidden): 152 pictures/s on the CPU, 0 errors.
- The default device (none set, or `config device default`): CUDA when the build has ONNX Runtime and the models have
  clip/image.onnx, else the CPU; a default that cannot use the GPU goes to the CPU without a warning (only an asked
  CUDA warns). Windows builds (no ONNX Runtime) keep the CPU.

## Testing tips that worked

- Phone UI: puppeteer-core with the installed Chrome, `KnownDevices['iPhone 13']`, `touchscreen.tap` (finger offsets
  matter: the check target is 48 px). The fast scroll and grid can be measured (MutationObserver counts, requests).
- GUI in a disconnected Windows session: screenshots with `PrintWindow(hwnd, dc, 0)` (flag 2 gives black), drive it with
  posted WM_KEYDOWN / WM_COMMAND and `TDM_CLICK_BUTTON` for task dialogs.
- Long-running jobs: background tasks of the session stop after 2 h; start them detached
  (WMI `Win32_Process.Create` of a .cmd) and watch their logs.
- Shell gotcha: bash heredocs here mangle `\\n` and backslashes in embedded Python; write scripts with the Write tool.

## Demo pictures (for public screenshots)

`demo_photos.py` (generated landscapes with EXIF dates 2015–2024, cameras, GPS of 8 cities, copies, bursts, dark and
blurry shots, coarse grain so they are not all "blurry"). Serve them from a `subst` drive (P:\Photos) so paths show no
username. It is in this repo under tools/ as demo_photos.py.

## What stays on the old machine

The user's real catalogue of the external drive L: (a Lomorage library, ~60,800 originals) at
%LOCALAPPDATA%\KairoPhoto, trash folder L:\KairoPhotoTrash, and a detached `kairophoto serve` on port 8642
(%LOCALAPPDATA%\KairoPhoto\run\serve.cmd). The drive and the catalogue are there; moving them is the user's call.
