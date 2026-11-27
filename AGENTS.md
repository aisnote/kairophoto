# kairophoto for coding agents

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
| `scan <folder>...` | `{ok, listed, unchanged, analysed, photos, videos, errors, missing, groups, seconds, error_samples[]}`; only new or changed files are analysed |
| `status` | counts: `all, photos, videos, suggest_delete, in_groups, errors, missing, trashed` (each `{count, bytes}`), `categories{}`, `flags{}`, `groups{exact, similar}`, `months[]`, `trash_dir`, `roots[]` |
| `query [filters]` | `{total, bytes, offset, files[]}` |
| `dupes [--kind exact\|similar]` | `{groups, bytes_to_free, list[{group, kind, count, best, files[ids]}]}` |
| `explain <id>` | the file, plus `why[]`: each flag with the measured value and the threshold |
| `trash <id>... \| --suggested [--dry-run] [--yes]` | `{results[{id, ok, path, to, error}], dry_run}` |
| `trash --copies [--dry-run] [--yes]` | dry run `{groups, files, bytes}`; else `{groups, checked, moved, moved_bytes, skipped[{id, path, error}]}`: every extra exact copy (of each set of identical files one stays), each compared byte for byte with the one kept and moved only if identical and another file on disk |
| `restore <id>... [--dry-run]` | `{results[{id, ok, path, from, error}], dry_run}` |
| `empty-trash [--all] [--dry-run] [--yes]` | dry run `{files, bytes, copies, copies_bytes}`; else `{checked, deleted, deleted_bytes, skipped[]}`: deletes for good the files in the trash of which an identical file is still kept (checked byte for byte again); `--all`: every file in the trash |
| `config trash <folder>` / `config show` | `{trash_dir}` / `{catalogue, trash_dir}` |
| `doctor` | `{ok, checks[{check, ok, detail}]}` |
| `search <text> [--limit N] [filters]` | `{text, searched, files[... score]}`: pictures by what they show (Chinese or English), best first |
| `ai [--threads N] [--device CPU\|GPU\|NPU\|AUTO\|CUDA]` | `{available, todo, done, errors, seconds, device, models, fallback?}`; `scan` runs it too (unless `--no-ai`) and reports it as `ai`. `fallback`: CUDA was asked but could not be used (why); the CPU did the work |
| `config device CPU\|GPU\|NPU\|AUTO\|CUDA\|default` | `{ai_device}`; `default` (or none set): NVIDIA graphics (CUDA, Linux build with the CUDA add-on) when usable, else the CPU. GPU/NPU/AUTO: Intel devices through OpenVINO |
| `people [--min 2] [--hidden]` | `{persons, faces, list[{person, name?, files, faces, cover, hidden}]}`: faces sorted by who they are, most pictures first |
| `people name <id> <name>` / `people merge <id> <into>` / `people hide\|show <id>` / `people not <face-id>` | `{ok}`; merges and "not this person" are kept by later sorting |
| `events [--min 3]` | `{events, list[{event, start, end, count, photos, videos, cover, place?, places[]}]}`: pictures taken close together (6 h gaps; 2 h when the place changes) |
| `places [--limit 100]` | `{with_gps, unnamed, list[{place, place_en, country, count}]}` |
| `serve [--port 8642]` | not JSON: runs the web page and prints its addresses (with the access token) |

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
