# KairoPhoto, for coding agents (Claude Code, Codex and others)

This folder holds kairophoto (`kairophoto.exe` on Windows, `kairophoto` on Linux), a photo and video catalogue for this
computer. The person you are working with wants to clean up and find their photos, often from their phone (Claude
Code's Remote Control, or any agent they reach from afar). Claude Code reads this file through CLAUDE.md; Codex and
other agents read it directly.

## Working with the person

- Run the program in this folder with `--json` and read its JSON: `.\kairophoto.exe <command> --json` in PowerShell
  on Windows, `./kairophoto <command> --json` on Linux. Tell the person the result in their language.
- First `doctor --json`. If the trash folder is not set, ask where it should be, then `config trash <folder>`. If ffmpeg
  is missing and they have videos, offer `get-ffmpeg.ps1` (Windows) or `./get-ffmpeg.sh` (Linux). On Linux with an
  NVIDIA card, when doctor says the GPU is not usable, offer `./get-cuda.sh` (about 2 GB, no root).
- When something seems wrong (files missing from the page, no faces, a clean-up that stopped), run `errors --json` and
  tell the person each cause in plain words with what to do. Files that could not be read are tried again by the next
  scan when the program's decoders changed (a newer version) or ffmpeg was installed; `scan <folder> --retry-errors`
  tries them again in any case.
- A first scan of a large library takes long (the AI looks at every picture: 8 to 10 a second on an older CPU, about
  150 on a recent one, over 1,000 with an NVIDIA GPU on Linux). Start it so that it keeps running and tell them;
  scanning again later only looks at what is new.
- Files are never changed. Only `trash` moves files (to the trash folder) and `restore` moves them back. Before any
  `trash`: run it with `--dry-run`, show what would move and why, and wait for the person to agree. Never pass `--yes`
  to `trash --suggested` without their go-ahead.
- Extra exact copies in one go: `trash --copies --dry-run`, show the count and space, then with their agreement
  `trash --copies --yes` (the file written to the disk first stays, whatever folder it is in; each other one is
  compared byte for byte with it; anything in doubt stays).
- `empty-trash` deletes for good and cannot be undone: `--dry-run` first, then `--yes` only when they agree. Without
  `--all` it deletes only copies of files still kept; `--all` also deletes files that exist nowhere else: say so.
- `serve` runs the web page (it keeps running): give them the address it prints that starts with their network's
  address (192.168…), which they can open on their phone.
- What it touches outside this folder: its catalogue (`%LOCALAPPDATA%\KairoPhoto` on Windows, `~/.local/share/KairoPhoto`
  on Linux; `--data <folder>` for another), the trash folder, and the network port of `serve`. An agent that runs
  commands in a sandbox (Codex does by default) needs these allowed by the person.
- Options come after the command: `./kairophoto doctor --data <folder> --json`, not `./kairophoto --data <folder> doctor`.
- A library kept by another program (Lomorage: `Photos/master` and `Photos/preview`) is understood: its thumbnails are
  not catalogued.

## The command line

kairophoto catalogues photo and video folders and helps clean them up. Use it through its command line with `--json`:
every command then prints exactly one JSON document on stdout (progress goes to stderr) and exits 0 (done), 1 (failed)
or 2 (wrong usage). Errors: `{"ok": false, "error": {"code", "message", "hint"}}`.

Files are never modified. Only `trash` moves files (to the trash folder the user set, keeping their path below the
scanned folder) and `restore` moves them back; `empty-trash` deletes what is in the trash for good. Always run `trash`
and `empty-trash` with `--dry-run` first and show the user what would happen; never pass `--yes` to `trash --suggested`,
`trash --copies` or `empty-trash` without the user's go-ahead. `empty-trash --all` deletes files that have no copy
anywhere else: say so plainly before asking.

## Commands

| command | what it returns (`--json`) |
|---|---|
| `scan <folder>...` | `{ok, listed, unchanged, analysed, reused, retried, gps_cleared, photos, videos, errors, missing, groups, seconds, error_samples[]}`; only new or changed files are analysed, and of those a content the catalogue already holds (in any folder) is only hashed: its analysis is taken (`reused`); `retried`: files that could not be read, tried again; `gps_cleared` (once, on a catalogue made before 2026-12): HEIC photos that had been given coordinates they do not have, taken off with their place |
| `status` | counts: `all, photos, videos, suggest_delete, in_groups, errors, missing, trashed` (each `{count, bytes}`), `categories{}`, `flags{}`, `groups{exact, similar}`, `months[]`, `trash_dir`, `roots[]` |
| `query [filters]` | `{total, bytes, offset, files[]}` |
| `dupes [--kind exact\|similar]` | `{groups, bytes_to_free, list[{group, kind, count, best, files[ids]}]}` |
| `explain <id>` | the file, plus `why[]`: each flag with the measured value and the threshold |
| `trash <id>... \| --suggested [--dry-run] [--yes]` | `{results[{id, ok, path, to, error}], dry_run}` |
| `trash --copies [--dry-run] [--yes]` | dry run `{groups, files, bytes}`; else `{groups, checked, moved, moved_bytes, skipped[{id, path, error}]}`: every extra exact copy (of each set of identical files, wherever they are, the one written to the disk first stays: the original), each compared byte for byte with the one kept and moved only if identical and another file on disk |
| `restore <id>... [--dry-run]` | `{results[{id, ok, path, from, error}], dry_run}` |
| `empty-trash [--all] [--dry-run] [--yes]` | dry run `{files, bytes, copies, copies_bytes}`; else `{checked, deleted, deleted_bytes, skipped[]}`: deletes for good the files in the trash of which an identical file is still kept (checked byte for byte again); `--all`: every file in the trash |
| `config trash <folder>` / `config show` | `{trash_dir}` / `{catalogue, trash_dir}` |
| `doctor` | `{ok, checks[{check, ok, detail}]}` |
| `errors [--since 7d\|12h\|all] [--limit 3]` | where things went wrong, each part `{count, groups[{cause or folder, count, explain?, todo?, examples[]}]}`: `unreadable` (files the scan could not read), `missing` (files gone, by folder), `ai` (the AI's and the face pass's failures), `log` (the program's own log `<catalogue>/logs/kairophoto.log`, plus `recent[{time, step, where, what}]`). Start here when something looks wrong |
| `scan <folder> --retry-errors` | the files that could not be read are tried again (otherwise only when they change, or when the decoders built in or ffmpeg changed since that folder's last scan: `retried` counts them) |
| `search <text> [--limit N] [filters]` | `{text, searched, files[... score]}`: pictures by what they show (Chinese or English), best first |
| `ai [--threads N] [--device CPU\|GPU\|NPU\|AUTO\|CUDA]` | `{available, todo, done, errors, seconds, device, models, fallback?}`; `scan` runs it too (unless `--no-ai`) and reports it as `ai`. `fallback`: CUDA was asked but could not be used (why); the CPU did the work |
| `config device CPU\|GPU\|NPU\|AUTO\|CUDA\|default` | `{ai_device}`; `default` (or none set): NVIDIA graphics (CUDA, Linux build with the CUDA add-on) when usable, else the CPU. GPU/NPU/AUTO: Intel devices through OpenVINO |
| `people [--min 2] [--hidden]` | `{persons, faces, list[{person, name?, files, faces, cover, hidden}]}`: faces sorted by who they are, most pictures first |
| `people name <id> <name>` / `people merge <id> <into>` / `people hide\|show <id>` / `people not <face-id>` | `{ok}`; merges and "not this person" are kept by later sorting |
| `events [--min 3]` | `{events, list[{event, start, end, count, photos, videos, cover, place?, places[]}]}`: pictures taken close together (6 h gaps; 2 h when the place changes) |
| `journey [--years 5 \| --from 2021 --to 2026] [--all] [--min 10] [--max N] [--show-home] [--with-people]` | `{from, to, years_text, stops[{place, place_en, country, lat, lon, start, end, pictures, picks[ids]}], homes[{year, place}], home_hidden, no_people, found, pictures, located, cities, countries}`: the trips of that time, in order, chosen trip by trip (every year's largest first; 16 stops at most for 5 years, 24 for 10; `--all`: every stop, with one picture or more unless `--min` is given: a long film, 6 s or so a stop) The film ends with a line that sums the way up, chosen by what it adds up to; `journey --endings [--ending-style poetic\|plain\|playful\|family\|newyear]` (with the same span) gives `{facts, lines[]}` instead of the stops, and `--ending TEXT` (`none`: numbers only) and `--ending-template star\|letter\|credits\|numbers\|newyear` set it: to write one, use only what `facts` says. (where one lives, each year, is left out unless `--show-home`; the photos shown are landscapes and places only (never documents, cards, screens or things), in which neither a face nor a person (also from behind, far away: models/person) was found, unless `--with-people`; where every photo of a stop has people in it, the parts of its photos with nobody in them, given in `picks` as `{id, part: [x, y, w, h]}`; the first time the person detector looks at the photos, which takes up to a minute). With `--video film.mp4 [--lang zh\|tw\|ja\|en] [--size 1080x1920\|1080x1080\|1920x1080] [--seconds N] [--no-photos] [--music ID|FILE] [--no-sounds]` (`--music list`: the 4 CC0 tracks that come with it) it renders the journey film (an animated map, for social media) with KairoFrame (installed separately: say so if it is missing), plus `film.png`; it takes a minute or two. The film shows the stops' photos: the person decides whether to share it |
| `films opening ID --style globe\|twist\|none`, `films closing ID --style globe\|none` (`--wait`) | how a journey film begins (a globe that comes down onto its map; `twist`: around the world, which turns out to be one country, refused where it is not so) and closes (the map folds back into the globe); only that part is made. By fixed rules, without an agent. Asked for a better or more personal opening, or a closing that answers it (`--spec FILE.json`): read `.claude/skills/journey-opening/SKILL.md` first. `journey --video` takes `--opening` (default `globe`) and `--closing` (default `none`) too |
| `films`, `films facts ID`, `films ending ID --text TEXT [--template ID] [--wait]`, `films preview ID --o FILE.jpg`, `films templates`, `films make`, `films remake\|stop\|go-on ID` | the journey films that the web page keeps (`serve` has to be running) and their endings. Asked to write an ending, or to make a new look for one: read `.claude/skills/journey-ending/SKILL.md` first. It works from place names, dates and totals, never from photos |
| `card <id> [--template ID] [--caption TEXT] [--lang zh\|tw\|ja\|en] [--no-place] [--o FILE.jpg]` | `{id, image, template, caption, people}`: the photo as a small poster for any day (JPEG, no metadata; needs KairoFrame and `models/fonts`). Without `--template`: the one that suits it best. `card --list`: the 30 templates; `card <id> --info`: the place, date, camera, scenes and lines they draw from. Coordinates are rounded to 0.1 degree. `--lang`, here and for `poster` and `journey`: `zh` Simplified Chinese, `tw` Traditional Chinese, `ja` Japanese, `en` English. The templates are in `src/web/card.js`, used by the web page's previews too |
| `poster <id> [--template night\|red\|palette\|polaroid\|blank\|window] [--caption TEXT] [--lang zh\|tw\|ja\|en] [--year 2027] [--no-place] [--no-brand] [--o FILE.jpg]` | `{id, image, template, caption, year, place_shown, people}`: that photo as a Happy New Year poster (JPEG without metadata, drawn by KairoFrame in a few seconds). The templates are frames with the photo whole and the words below it; `window` crops the photo and sets the year across its lower edge. To write the caption yourself: `poster <id> --prepare` gives `{image, taken, place, place_en, labels, people, lines, lines_en}` (`lines`: what kairophoto itself would choose, by what the photo shows), where `image` is a reduced copy without metadata. Looking at it sends the photo to your model's provider: only the one photo the person chose, and only after they agreed. One or two short sentences fit |
| `places [--limit 100]` | `{with_gps, unnamed, list[{place, place_en, country, count}]}` |
| `serve [--port 8642] [--no-token]` | not JSON: runs the web page and prints its addresses (with the access token; `--no-token`: plain addresses, anyone on the network can open the page) |

`query` filters: `--category photo|video|screenshot|selfie|people|landscape|document|food|pet|saved`, `--kind photo|video`,
`--flag screenshot|selfie|blurry|dark|overexposed|tiny|short_video|no_date|no_camera|people|landscape|document|food|pet`, `--suggest` (suggested for
deletion), `--grouped`, `--group <id>`, `--event <id>`, `--person <id>`, `--place <name>` (Chinese or English, part of
it), `--country <ISO code>`, `--q <text>` (path, camera, lens, place), `--from 2024-01-01 --to 2025-01-01` (taken
time, local), `--sort taken|oldest|size|path|group`, `--status ok|trashed|missing|error|all`, `--limit N` (up to 5000),
`--offset N`.

A file: `{id, path, rel, kind, ext, size, width, height, duration?, taken, lat?, lon?, make?, model?, lens?, flags[],
category, group?, group_kind?, best?, suggest_delete, reason?, sharpness, brightness, status, error?, trash_path?,
faces?, face_area?, labels?, place?, place_en?, country?, event?}`; `explain` and the web API's single file also give
`face_list[{face, box[x, y, w, h], person?, name?}]`. `labels`: what CLIP sees, as shares (people, landscape, document, food, pet, screen, object,
art, place); `faces`, `labels` and the categories people/landscape/document/food/pet exist once the AI pass has run.
`reason` says why a file is suggested for deletion ("nearly the same as …", "an exact copy of …", "very blurry", …).

## A clean-up, step by step

1. `kairophoto doctor --json`; if the trash folder is not set, ask the user where it should be, then `config trash`.
2. `kairophoto scan <folder> --json`.
3. `kairophoto dupes --json` and `kairophoto query --suggest --json`: summarise for the user (counts, space to free,
   a few examples with their reasons).
4. With the user's agreement: `kairophoto trash <ids> --dry-run --json`, show it, then without `--dry-run`.
5. `kairophoto serve` lets the user look and decide on a web page instead.
