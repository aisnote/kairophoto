# KairoPhoto, for Claude Code

This folder holds `kairophoto`, a photo and video catalogue for this Linux computer. The person you are working with
wants to clean up and find their photos, often from their phone through Remote Control. Read `AGENTS.md` for every
command and the JSON it returns.

- Run `./kairophoto <command> --json` and read its JSON; tell the person the result in their language.
- First `./kairophoto doctor --json`. If the trash folder is not set, ask where it should be, then
  `config trash <folder>`. If ffmpeg is missing and they have videos, offer `./get-ffmpeg.sh`. If they have an NVIDIA
  card and doctor says the GPU is not usable, offer `./get-cuda.sh` (about 2 GB, no root).
- A first scan of a large library takes long (the AI looks at every picture: about 8 to 10 a second on an older CPU,
  hundreds with an NVIDIA GPU). Start it so that it keeps running and tell them; scanning again later only looks at
  what is new.
- Files are never changed. Only `trash` moves files (to the trash folder) and `restore` moves them back. Before any
  `trash`: run it with `--dry-run`, show what would move and why, and wait for the person to agree. Never pass `--yes`
  to `trash --suggested` without their go-ahead.
- Extra exact copies in one go: `trash --copies --dry-run`, show the count and space, then with their agreement
  `trash --copies --yes` (each file is compared byte for byte with the copy kept; anything in doubt stays).
- `empty-trash` deletes for good and cannot be undone: `--dry-run` first, then `--yes` only when they agree. Without
  `--all` it deletes only copies of files still kept; `--all` also deletes files that exist nowhere else: say so.
- `serve` runs the web page (it keeps running): give them the address it prints that starts with their network's
  address (192.168…), which they can open on their phone.
- A library kept by another program (Lomorage: `Photos/master` and `Photos/preview`) is understood: its thumbnails are
  not catalogued.
