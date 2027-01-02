# kairophoto

[简体中文](README.md) | [繁體中文](README.zh-TW.md) | [日本語](README.ja.md) | English · Product page: https://aisnote.github.io/kairophoto-app/

Scans folders of photos and videos and builds a catalogue (SQLite + WebP thumbnails). It finds duplicate photos,
screenshots, selfies, non-camera pictures and failed shots; groups photos by the people in them (faces); organises them by
where they were taken (offline reverse lookup to a town) and by event; shows everything on a web page on your local network;
and moves what you do not want to a trash folder you choose (restorable).

**Your original files are never modified.** Only `trash` (or "Move to trash" on the web page) moves files, and only into the
trash folder you set, keeping their sub-path under the scanned folder; `restore` puts them back where they were.

## Usage

```
kairophoto config trash D:\PhotoTrash        # set the trash folder first (needed for deleting)
kairophoto scan D:\Photos E:\Phone            # scan (later scans only process new and changed files; Ctrl+C stops, the next scan resumes)
kairophoto status                             # counts, groups, flags
kairophoto serve                              # start the web page; prints an address with an access token, open it on any device on the LAN
kairophoto serve --no-token                   # address without a token (home network): anyone on the same network can open it and move to trash
kairophoto dupes                              # duplicate and similar groups, with the one to keep in each
kairophoto query --suggest                    # files suggested for deletion, with the reason
kairophoto explain 123                        # why a file was classified the way it was
kairophoto trash 123 456 --dry-run            # preview first, then drop --dry-run to actually move
kairophoto trash --suggested --dry-run        # everything suggested; add --yes once you have checked
kairophoto restore 123                        # put back from the trash
kairophoto doctor                             # check the catalogue, trash folder, ffmpeg and AI
kairophoto search "sunset at the beach"       # search by what is in the picture (Chinese or English)
kairophoto ai                                 # run the AI analysis only (scan runs it right after by default; can be stopped and resumed)
kairophoto config device GPU                  # device for the AI: CPU (default), GPU (Intel graphics), NPU, AUTO
kairophoto people                             # people: everyone grouped by face (who appears in two or more photos)
kairophoto people name 12 Mom                 # name a person; people merge 12 34 merges; people hide 12 hides; people not <face id> removes a wrong face
kairophoto query --person 12                  # one person's photos
kairophoto events                             # events: photos taken in the same period at the same place (3 or more)
kairophoto query --event 123 --sort oldest    # the photos of one event, in order
kairophoto places                             # where photos were taken; query --place Pleasanton / --country US
kairophoto card 12345                         # one photo as a small poster in one of 30 templates, by default the best suited (--list; --template ID; --caption TEXT; --no-place; --lang en|ja|tw; needs KairoFrame)
kairophoto poster 12345                       # one photo as a Happy New Year poster (--template night|red|palette|polaroid|blank|window; --caption TEXT; --no-place; --lang en|ja|tw; needs KairoFrame)
kairophoto journey --video journey.mp4        # the journey film: the last 5 years of trips as an animated map (--years 10; --lang en; --size 1080x1080)
```

The journey film (`journey`; on the web page, under "Journey films", where the films made are kept, made again, renamed and deleted): a flight from place to place in time order, with the year, the
place, the dates and a few photos, and at the end the whole route and the totals; portrait 9:16 (square and landscape too),
ready for social media. Where you live (each year, the place of most days with pictures, and 40 km around it) is left out
unless `--show-home` is given, and the photos are landscapes and places only (never documents, cards, screens or things) in which no face and no person (from behind or far away too: the person detector in
`models/person`) was found, unless `--with-people` is given.
Stops are chosen trip by trip: every year's largest trip first, up to 8 stops a trip, 16 stops at most for 5 years and 24
for 10 (`--max`), or every stop with `--all`, for a long film; the film ends with a line chosen by what the way adds up to (`--ending-style poetic|plain|playful|family|newyear`, your own with `--ending TEXT`, `none` for the numbers only, `--ending-template star|letter|credits|numbers|newyear`, or one of your own; `--endings` lists them), and the page can change the ending alone, without making the whole film again, or Claude Code writes it for you (the `journey-ending` skill in the package, with `kairophoto films`); a stop needs 10 pictures (`--min`; one with `--all`) and is named after a big city near it when there is one ("Tokyo",
not the district). Music: one of the 4 that come with it (CC0, public domain: `--music list`), your own file (`--music FILE`;
on the page, from the phone) or none; a soft whoosh and pop for the flights and photos (`--no-sounds`; CC0, from Kenney).
The film opens with a turning globe that comes down onto its map (`--opening globe|twist|none`; `twist`: around the world, which turns out to
be one country, only where it is so), and can close with the map folding back into the globe (`--closing globe`). Both are made by
fixed rules, no AI assistant needed, and can be changed alone on the page; for a more creative pair, Claude Code writes them (the `journey-opening` skill in the package).
[KairoFrame](https://github.com/aisnote/kairoframe) renders it (installed separately); the map is
`models/world.json` (Natural Earth, public domain, made by `tools/make_world.py`).

Every command takes `--json` (one JSON document on stdout) and `--data <folder>` (where the catalogue lives; default
`%LOCALAPPDATA%\KairoPhoto` on Windows, `$XDG_DATA_HOME/KairoPhoto` or `~/.local/share/KairoPhoto` on Linux).
Exit codes: 0 success, 1 failure, 2 usage error.

Videos (and gif, bmp, tiff) need `ffmpeg` and `ffprobe`: beside kairophoto, in its `ffmpeg` sub-folder, or on PATH.

The web page speaks English, Japanese and Chinese (simplified and traditional): the browser's language by default, another one
under "Filters".

## What it recognises

| Category / flag | How it is decided |
|---|---|
| Exact duplicate | same file content hash (xxh3-128) |
| Similar | perceptual hashes (pHash + dHash) close together; the closer in time the shots, the more difference is allowed (widest for bursts within 10 seconds); screenshots must be almost identical |
| Which one to keep | the sharpest of those with at least 70% of the largest resolution; among identical files, the shortest and oldest path |
| Screenshot | the iOS screenshot marker, the file name, or no camera data and a screen size (JPGs exclude common export sizes such as 1080×1920) |
| Selfie | the EXIF lens is the front camera |
| Non-camera picture | no camera data: saved from an app or the web, forwarded, edited |
| Blurry | the Laplacian variance of the sharpest 32×32 blocks at 320 px is below 450 (iPhone photos: median about 2700) |
| Too dark / overexposed / small / short video | brightness, share of blown-out pixels, long side < 640, video < 1.5 s |
| Suggested for deletion | the ones not kept in each group; dark and blurry; very blurry; videos under 1.5 s |
| People | face detection (face-detection-retail-0004) finds a face and CLIP does not object, or CLIP thinks it shows people (from behind, far away) |
| Scenery / documents / food / pets | Chinese-CLIP ViT-B/16 zero-shot classification: compared with a set of Chinese descriptions, probability of the class ≥ 50% |
| Search by content | cosine similarity between the text and each picture's CLIP vector, closest first |
| Not counted as people | anime, cartoons, people in paintings: CLIP's probability of an illustration is at least that of people |
| People (the same person) | faces are found again at about 1600 px in photos of people, aligned on five landmarks, and face-reidentification-retail-0095 gives a 256-dimensional feature; each face goes to the most similar person (cosine with that person's mean face ≥ 0.50), otherwise it starts a new person; two people whose mean faces are ≥ 0.60 alike are merged (not if both have names). Measured on 1042 LFW faces (80 people + 300 distractors): faces grouped together are 100% right, and 98.3% of those that belong together are together. Your merges and "not this person" are kept |
| Place | the nearest town within 50 km of the GPS position (GeoNames places of 1000+ people, about 170,000, offline); Chinese names first, English names too |
| Event | camera photos in shooting order, split where the gap is over 6 hours, or the place changes and the gap is over 2 hours; screenshots and non-camera pictures are left out |

## AI (OpenVINO)

The AI analysis reads only the thumbnails in the catalogue, never the original files. Models go in `models` beside
kairophoto (or in the catalogue folder, or `KAIROPHOTO_MODELS`): `clip` (image.xml, text.xml, vocab.txt), `face` (three Open
Model Zoo models), `places.tsv`, `cities.tsv` and `world.json`. `tools/export_models.py` makes the first two (needs torch, transformers, openvino, nncf);
`tools/make_places.py <geonames folder> <models folder> [OpenCC's TSCharacters.txt]` makes the table of places (from
GeoNames' cities1000.zip, admin1CodesASCII.txt, countryInfo.txt).

Speed (Xeon E5-1650 v4, 6 cores, CPU): CLIP image encoding about 10 pictures a second (the limit of ViT-B/16 on this CPU:
INT8 quantisation is not faster, hyper-threading adds 17%), face detection 260 a second; 100,000 pictures take about 3 hours,
in the background — duplicates, screenshots and blur can be looked at as soon as the scan ends. Face features (people photos
only, read from the originals): 135 a second on LFW's small pictures; for phone originals most of the time goes into decoding.
100,000 records with 33,000 faces: grouping takes 2.9 s, 0.15 s when there are no new faces. Newer CPUs (VNNI/AMX), Intel
graphics or an NPU are much faster. On Linux, an NVIDIA card runs the models through ONNX Runtime with CUDA
(`KAIROPHOTO_ONNXRUNTIME_DIR`): on an RTX 5090, CLIP about 2,900 pictures a second against 166 on the CPU.

File types are told by their header, not only by the extension (phones often save HEIC as .jpg).

## Building (Windows, MSYS2 UCRT64)

```
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,sqlite3,libjpeg-turbo,libpng,libwebp,libheif,xxhash}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DKAIROPHOTO_OPENVINO_DIR=<openvino_toolkit_windows_2026.4.1>/runtime
cmake --build build
build/kp_tests.exe                # tests
build/kp_tests.exe --bench 100000 # timing of each catalogue operation with 100,000 records
build/kp_tests.exe --clip <models> # the C++ tokenizer and encoders against Python's reference results, and inference speed
```

Linux release builds: `tools/build_linux_release.sh` (in an Ubuntu 22.04 container) and `tools/package_linux.sh`.

Third party: cpp-httplib (MIT) and TinyEXIF (BSD-2) in `third_party/`; SQLite, libjpeg-turbo, libpng, libwebp, libheif +
libde265; OpenVINO (Apache 2.0, C API: its Windows build is compiled with MSVC, this project uses MinGW); models Chinese-CLIP
(Apache 2.0), face-detection-retail-0004 / landmarks-regression-retail-0009 / face-reidentification-retail-0095 (Apache 2.0);
place data GeoNames (CC BY 4.0).

KairoPhoto itself: GNU AGPL-3.0 (see `LICENSE`), Copyright © 2026 aisnote. Under the AGPL you may use, change and share it
for free, commercially too, provided that a changed version you share, or let others use over a network (an online photo
service, for example), comes with its whole source code under the AGPL. To use it without those conditions (in a
closed-source product or service, for example), a **commercial licence** is available: ask on
[GitHub Issues](https://github.com/aisnote/kairophoto/issues). v0.6.0 and earlier were released under MIT and stay so.
Before contributing, see [CONTRIBUTING.md](CONTRIBUTING.md).

## Releasing

```
bash tools/build_libheif.sh <work> <prefix>       # a decode-only libheif.dll (libde265 + dav1d, LGPL; MSYS2's libheif links the GPL x265)
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DKAIROPHOTO_STATIC=ON       -DKAIROPHOTO_HEIF_DIR=<prefix> -DKAIROPHOTO_OPENVINO_DIR=<openvino_toolkit_windows_vc_mt_2026.4.1>/runtime
cmake --build build-release
OPENVINO=... MODELS=... HEIF=<prefix> bash tools/package.sh v0.2.0   # dist/kairophoto-win64-v0.2.0.zip
```

The package holds kairophoto.exe (SQLite, libjpeg-turbo, libpng, libwebp, zlib and the C++ runtime linked statically),
libheif.dll, the OpenVINO DLLs (the vc_mt build: no Visual C++ runtime needed), models\, the licences, and get-ffmpeg.ps1
(downloads an LGPL ffmpeg).
