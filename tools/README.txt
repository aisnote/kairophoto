KairoPhoto - a catalogue of your photos and videos, on your own Windows PC
=========================================================================

English
-------
Finds exact copies and near duplicates (and the best of each group), screenshots, selfies, blurry, dark and very short
shots; sorts pictures by what they show (people, landscapes, documents, food, pets) and by person (faces), by place
(offline, from GPS) and by event; searches by description, in English or Chinese. Browse it all from your phone or any
browser on your network, and move what you do not want to a trash folder of your choosing (and back). Your files are
never changed or uploaded; everything, the AI included, runs on this PC.

Start:
  1. Unzip anywhere (for example C:\KairoPhoto) and open a terminal in that folder.
  2. For videos, once:  powershell -NoProfile -ExecutionPolicy Bypass -File get-ffmpeg.ps1
  3. kairophoto config trash D:\PhotoTrash    the trash folder (deleting needs it)
  4. kairophoto scan D:\Photos                 scan (later scans only look at new and changed files; Ctrl+C stops)
  5. kairophoto serve                          the web page: open the address it prints on any device of your network
  6. kairophoto --help                         every command; each takes --json

The catalogue lives in %LOCALAPPDATA%\KairoPhoto (--data to choose another). kairophoto doctor checks everything. kairophoto errors shows what went wrong, by cause.
  kairophoto people / events / places / dupes / search "sunset at the beach"
  kairophoto journey --video journey.mp4   the last 5 years of trips as an animated map, for social media (needs KairoFrame)
  kairophoto card 12345                  one photo as a small poster, 30 templates (also on the page; needs KairoFrame)
  kairophoto poster 12345                one photo as a Happy New Year poster (needs KairoFrame)
  kairophoto trash --copies --dry-run    every extra exact copy (each checked byte for byte first); then --yes to move them
  kairophoto empty-trash --dry-run       delete for good the copies in the trash (--all: everything); then --yes

With a coding agent: open a terminal in this folder and run claude (Claude Code) or codex (Codex); AGENTS.md tells it
how to use KairoPhoto (Claude Code reads it through CLAUDE.md).
To drive it from your phone: claude remote-control (see https://aisnote.github.io/kairophoto-app/).


中文
----
照片和视频的目录库：找出完全相同和几乎相同的照片（每组推荐保留最好的一张）、截图、自拍、模糊、过暗和很短的视频；
按画面分类（人物、风景、文档、美食、宠物），按人脸归到每个人，按拍摄地点（离线，用 GPS）和事件整理；按画面内容搜索
（中文或英文）。在手机或内网任何浏览器里浏览，把不要的移到你指定的回收站目录（可以恢复）。原始文件不会被修改，也不会
上传；包括 AI 在内，一切都在这台电脑上运行。

开始：
  1. 解压到任意目录（例如 C:\KairoPhoto），在这个目录打开终端。
  2. 需要处理视频的话，运行一次：powershell -NoProfile -ExecutionPolicy Bypass -File get-ffmpeg.ps1
  3. kairophoto config trash D:\PhotoTrash        设置回收站目录（删除功能需要）
  4. kairophoto scan D:\Photos                     扫描（之后再扫只处理新增和改动的文件；Ctrl+C 可中断）
  5. kairophoto serve                              启动网页，用打印出的地址在内网任意设备打开
  6. kairophoto --help                             所有命令；每个命令都支持 --json

目录库在 %LOCALAPPDATA%\KairoPhoto（可用 --data 指定）。kairophoto doctor 检查一切是否就绪。kairophoto errors 按原因列出哪里出了错。
  kairophoto people / events / places / dupes / search "海边的日落"
  kairophoto journey --video 旅程.mp4       过去 5 年的旅行做成地图动画，可以发社交媒体（需要安装 KairoFrame）
  kairophoto card 12345                  把一张照片做成小海报，30 个模板（网页上也有；需要安装 KairoFrame）
  kairophoto poster 12345                把一张照片做成新年海报（需要安装 KairoFrame）
  kairophoto trash --copies --dry-run    所有多余的完全相同副本（移动前逐字节核对）；确认后加 --yes 移到回收站
  kairophoto empty-trash --dry-run       永久删除回收站里的重复副本（--all：全部）；确认后加 --yes

配合 AI 编程助手：在这个目录打开终端运行 claude（Claude Code）或 codex（Codex），AGENTS.md 会告诉它怎么用
KairoPhoto（Claude Code 通过 CLAUDE.md 读到它）。
想在手机上遥控：claude remote-control（见 https://aisnote.github.io/kairophoto-app/）。
