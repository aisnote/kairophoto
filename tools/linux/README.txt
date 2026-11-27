KairoPhoto - a catalogue of your photos and videos, on your own Linux computer
==============================================================================

English
-------
Finds exact copies and near duplicates (and the best of each group), screenshots, selfies, blurry, dark and very short
shots; sorts pictures by what they show (people, landscapes, documents, food, pets) and by person (faces, in photos and
videos), by place (offline, from GPS) and by event; searches by description, in English or Chinese. Browse it all from
your phone or any browser on your network, and move what you do not want to a trash folder of your choosing (and back).
Your files are never changed or uploaded; everything, the AI included, runs on this computer.

Needs: 64-bit Linux (x86-64) with glibc 2.35 or newer (Ubuntu 22.04+, Debian 12+, Fedora 36+). No root, no installer.

Start:
  1. tar -xJf kairophoto-linux-x64-*.tar.xz      and open a terminal in the folder it makes
  2. For videos, once: ./get-ffmpeg.sh           (or your distribution's ffmpeg: sudo apt install ffmpeg)
  3. ./kairophoto config trash ~/PhotoTrash      the trash folder (deleting needs it)
  4. ./kairophoto scan ~/Pictures /media/disk    scan (later scans only look at new and changed files; Ctrl+C stops)
  5. ./kairophoto serve                          the web page: open the address it prints on any device of your network
  6. ./kairophoto --help                         every command; each takes --json

NVIDIA graphics (optional, about 15x faster AI): ./get-cuda.sh downloads the CUDA add-on and NVIDIA's libraries (about
2 GB, no root; needs the NVIDIA driver for CUDA 13, 580 or newer). The AI then uses the GPU by itself; without a usable
GPU it uses the CPU. ./kairophoto doctor says which.

The catalogue lives in ~/.local/share/KairoPhoto (or $XDG_DATA_HOME/KairoPhoto; --data to choose another).
  ./kairophoto trash --copies --dry-run    every extra exact copy (each checked byte for byte first); then --yes to move them
  ./kairophoto empty-trash --dry-run       delete for good the copies in the trash (--all: everything); then --yes
  ./kairophoto people / events / places / dupes / search "sunset at the beach"

With a coding agent: open a terminal in this folder and run claude (Claude Code) or codex (Codex); AGENTS.md tells it
how to use KairoPhoto (Claude Code reads it through CLAUDE.md).
To drive it from your phone: claude remote-control (see https://aisnote.github.io/kairophoto-app/).


中文
----
照片和视频的目录库：找出完全相同和几乎相同的照片（每组推荐保留最好的一张）、截图、自拍、模糊、过暗和很短的视频；
按画面分类（人物、风景、文档、美食、宠物），按人脸归到每个人（照片和视频都算），按拍摄地点（离线，用 GPS）和事件整理；
按画面内容搜索（中文或英文）。在手机或内网任何浏览器里浏览，把不要的移到你指定的回收站目录（可以恢复）。原始文件不会
被修改，也不会上传；包括 AI 在内，一切都在这台电脑上运行。

需要：64 位 Linux（x86-64），glibc 2.35 或更新（Ubuntu 22.04+、Debian 12+、Fedora 36+）。不需要 root，不用安装。

开始：
  1. tar -xJf kairophoto-linux-x64-*.tar.xz      在解出的目录里打开终端
  2. 需要处理视频的话，运行一次：./get-ffmpeg.sh（或者用系统的 ffmpeg：sudo apt install ffmpeg）
  3. ./kairophoto config trash ~/PhotoTrash      设置回收站目录（删除功能需要）
  4. ./kairophoto scan ~/Pictures /media/disk    扫描（之后再扫只处理新增和改动的文件；Ctrl+C 可中断）
  5. ./kairophoto serve                          启动网页，用打印出的地址在内网任意设备打开
  6. ./kairophoto --help                         所有命令；每个命令都支持 --json

NVIDIA 显卡（可选，AI 快约 15 倍）：./get-cuda.sh 下载 CUDA 附加包和 NVIDIA 的运行库（约 2 GB，不需要 root；需要支持
CUDA 13 的 NVIDIA 驱动，580 或更新）。之后 AI 自动用显卡；显卡用不了时自动用 CPU。./kairophoto doctor 会说明用的是哪个。

目录库在 ~/.local/share/KairoPhoto（或 $XDG_DATA_HOME/KairoPhoto；可用 --data 指定）。
  ./kairophoto trash --copies --dry-run    所有多余的完全相同副本（移动前逐字节核对）；确认后加 --yes 移到回收站
  ./kairophoto empty-trash --dry-run       永久删除回收站里的重复副本（--all：全部）；确认后加 --yes
  ./kairophoto people / events / places / dupes / search "海边的日落"

配合 AI 编程助手：在这个目录打开终端运行 claude（Claude Code）或 codex（Codex），AGENTS.md 会告诉它怎么用
KairoPhoto（Claude Code 通过 CLAUDE.md 读到它）。
想在手机上遥控：claude remote-control（见 https://aisnote.github.io/kairophoto-app/）。
