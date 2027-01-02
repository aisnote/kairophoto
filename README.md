# kairophoto

简体中文 | [繁體中文](README.zh-TW.md) | [日本語](README.ja.md) | [English](README.en.md) · 产品页：https://aisnote.github.io/kairophoto-app/

扫描照片和视频文件夹，建一个目录库（SQLite + WebP 缩略图），找出重复照片、截图、自拍、非相机图片和拍坏的照片，
按人脸把照片归到每个人，按拍摄地点（离线反查城市）和事件整理，在内网网页上浏览，把不要的移到你指定的回收站目录（可以恢复）。

**原始文件不会被修改。** 只有 `trash`（或网页上的"移到回收站"）会移动文件，并且只移到你设置的回收站目录，
保留原来在扫描目录下的子路径；`restore` 把它们放回原处。

## 用法

```
kairophoto config trash D:\PhotoTrash        # 先设置回收站目录（删除功能需要）
kairophoto scan D:\Photos E:\Phone            # 扫描（之后再扫只处理新增和改动的文件；Ctrl+C 可中断，下次接着扫）
kairophoto status                             # 数量、分组、各类标记
kairophoto serve                              # 启动网页，打印带访问令牌的地址，在内网任意设备打开
kairophoto serve --no-token                   # 地址不带令牌（家里的网络）：同一网络里谁都能打开、能移到回收站
kairophoto dupes                              # 重复和相似组，每组推荐保留哪张
kairophoto query --suggest                    # 建议删除的文件及理由
kairophoto explain 123                        # 某个文件为什么被这样分类
kairophoto trash 123 456 --dry-run            # 先预览，再去掉 --dry-run 真正移动
kairophoto trash --suggested --dry-run        # 所有建议删除的；确认后加 --yes
kairophoto restore 123                        # 从回收站放回原处
kairophoto doctor                             # 检查目录库、回收站目录、ffmpeg、AI
kairophoto search 海边的日落                   # 按画面内容搜索（中文或英文）
kairophoto ai                                 # 只做 AI 分析（scan 默认扫完就接着做；可中断，再运行接着做）
kairophoto config device GPU                  # AI 用哪个设备：CPU（默认）、GPU（Intel 显卡）、NPU、AUTO
kairophoto people                             # 人物：按人脸归好的每个人（出现在两张以上照片里的）
kairophoto people name 12 妈妈                 # 给人物命名；people merge 12 34 合并；people hide 12 隐藏；people not <人脸编号> 去掉认错的脸
kairophoto query --person 12                  # 某个人的照片
kairophoto events                             # 事件：同一时间段、同一地点拍的照片（至少 3 张）
kairophoto query --event 123 --sort oldest    # 一个事件里的照片，按先后
kairophoto places                             # 拍摄地点；query --place 普莱森顿 / --country US
kairophoto card 12345                         # 小海报：30 个模板（旅行、电影、杂志、画廊、胶片、东方、取色、字体、手账、节日），默认用最配照片的一个（--list 看全部；--template 编号；--caption 文字；--no-place；--lang tw|ja|en；需要 KairoFrame）
kairophoto poster 12345                       # 新年海报：把一张照片做成 Happy New Year 小海报（--template night|red|palette|polaroid|blank|window；--caption 祝福语；--no-place；--lang tw|ja|en；需要 KairoFrame）
kairophoto journey --video 旅程.mp4            # 旅程视频：过去 5 年去过的地方做成地图动画（--years 10；--lang en；--size 1080x1080）
```

旅程视频（`journey`，网页上在“旅程视频”里，那里也能重新生成、改名、删除做过的视频）：按时间一站站飞过去过的地方，显示年份、地名、日期和几张照片，最后是整条路线和统计；
竖屏 9:16（也可以方形、横屏），可以直接发社交媒体。常住地（每年拍照天数最多的地方，周围 40 公里内）默认不出现在视频里，
`--show-home` 才放进去；照片只用风景、场所类的（文档、卡片、屏幕、物品都不用），默认只用既没检测到人脸、也没检测到人（背影、远处的人也算，用 `models/person` 的人物检测模型）的照片，`--with-people` 才用有人的；某一站每张照片都有人时，裁出其中没有人的部分来用；按一次次旅行来选：每年最大的那次旅行先进，一次旅行最多 8 站，5 年最多 16 站、10 年 24 站（`--max`）；`--all` 把所有站点都放进去，做成长视频；结尾有一句按足迹挑选的话（`--ending-style poetic|plain|playful|family|newyear`，`--ending 自己的话`，`none` 不要，`--ending-template star|letter|credits|numbers|newyear`，也可以自己做模板；`--endings` 列出可选的句子），网页上可以单独改结尾，不用重做整个视频；也可以让 Claude Code 来写（包里带 `journey-ending` skill，命令是 `kairophoto films`）；每站至少 10 张照片（`--min`，`--all` 时 1 张就算），附近有大城市时用城市名（“东京”而不是街区名）。背景音乐可选内置的 4 首（CC0，公有领域：`kairophoto journey --music list`）、自己的音乐文件（`--music 文件`，网页上可以从手机选）或不要；
视频默认以一个转动的地球开场，再落到地图上（`--opening globe|twist|none`；`twist`：说是环游世界，其实都在一个国家，只在真是这样时可用），还可以在结尾后让地图合拢回地球（`--closing globe`）；这些按固定规则生成，不需要 AI 助手，网页上可以单独更换；想要更有创意的，可以让 Claude Code 来写（包里的 `journey-opening` skill）。
飞往下一站和照片出现时有轻微音效（`--no-sounds` 关掉，CC0，来自 Kenney）。视频由
[KairoFrame](https://github.com/aisnote/kairoframe) 生成（需要另外安装），地图是 `models/world.json`（Natural Earth，公有领域，
`tools/make_world.py` 生成）。

每个命令都支持 `--json`（stdout 输出一个 JSON 文档）和 `--data <目录>`（目录库位置，Windows 默认 `%LOCALAPPDATA%\KairoPhoto`，
Linux 默认 `$XDG_DATA_HOME/KairoPhoto` 或 `~/.local/share/KairoPhoto`）。
退出码：0 成功，1 失败，2 用法错误。

视频（以及 gif、bmp、tiff）需要 `ffmpeg` 和 `ffprobe`（Windows 上是 `.exe`）：放在 kairophoto 旁边、它的 `ffmpeg` 子目录里，或在 PATH 上。

网页支持简体中文、繁体中文、日文和英文：默认跟随浏览器的语言，可以在“筛选”里切换。

## 识别什么

| 类别 / 标记 | 怎么判断 |
|---|---|
| 完全重复 | 文件内容哈希（xxh3-128）相同 |
| 相似 | 感知哈希（pHash + dHash）接近；拍摄时间越近允许的差异越大（10 秒内的连拍最宽），截图要求几乎完全一样 |
| 每组保留哪张 | 分辨率不低于最大的 70% 中最清晰的；完全相同的保留路径最短、最早的 |
| 截图 | iOS 的截图标记、文件名、或没有相机信息且是屏幕尺寸（JPG 排除 1080×1920 等常见导出尺寸） |
| 自拍 | EXIF 镜头是前置摄像头 |
| 非相机图片 | 没有相机信息：从 App / 网上保存的、转发的、编辑过的 |
| 模糊 | 320 像素下最清晰的那些 32×32 块的拉普拉斯方差低于 450（iPhone 照片中位数约 2700） |
| 过暗 / 过曝 / 小图 / 短视频 | 亮度、过曝像素比例、长边 < 640、视频 < 1.5 秒 |
| 建议删除 | 每组里不保留的；又暗又糊的；非常模糊的；不到 1.5 秒的视频 |
| 人物 | 人脸检测（face-detection-retail-0004）找到人脸且 CLIP 不反对，或 CLIP 认为是人物（背影、远处的人） |
| 风景 / 文档 / 美食 / 宠物 | Chinese-CLIP ViT-B/16 零样本分类：和一组中文描述比较，属于这一类的概率 ≥ 50% |
| 按画面搜索 | 文字和每张图的 CLIP 向量的余弦相似度，最相近的在前 |
| 不算人物 | 动漫、卡通、画里的人物：CLIP 认为是插画的概率不低于人物的 |
| 人物（同一个人） | 人物照片按约 1600 像素重新找人脸，按五个关键点对齐，face-reidentification-retail-0095 得到 256 维特征；每张脸归到最像的人（和此人平均脸的余弦 ≥ 0.50），否则成为新的人；平均脸相似度 ≥ 0.60 的两个人合并（两个都有名字的不合并）。在 LFW 的 1042 张（80 人 + 300 个干扰）上测：归到一起的脸 100% 正确，该在一起的 98.3% 在一起。你做的合并、"不是这个人"会被保留 |
| 地点 | GPS 位置 50 公里内最近的城镇（GeoNames 1000 人以上的地方，约 17 万个，离线），中文名优先 |
| 事件 | 相机照片按拍摄时间排列，间隔超过 6 小时、或换了地点且间隔超过 2 小时就分开；截图和非相机图片不算 |

## AI（OpenVINO）

AI 分析只读目录库里的缩略图，不碰原文件。模型放在 kairophoto 旁边的 `models\`（或目录库目录里，或 `KAIROPHOTO_MODELS`）：
`clip\`（image.xml、text.xml、vocab.txt）、`face\`（三个 Open Model Zoo 模型）、`places.tsv`、`cities.tsv` 和 `world.json`。`tools/export_models.py` 生成前两个
（需要 torch、transformers、openvino、nncf），`tools/make_places.py <geonames 目录> <models 目录> [OpenCC 的 TSCharacters.txt]` 生成地点表
（GeoNames 的 cities1000.zip、admin1CodesASCII.txt、countryInfo.txt）。

速度（Xeon E5-1650 v4，6 核，CPU）：CLIP 图像编码约每秒 10 张（ViT-B/16 在这颗 CPU 上的上限：INT8 量化不更快，打开超线程 +17%），
人脸检测每秒 260 张；10 万张约 3 小时，在后台做，扫描完就可以先看重复、截图、模糊。人脸特征（只对人物照片，要读原图）：
LFW 的小图每秒 135 张，手机原图主要花在解码上。10 万条记录、3.3 万张脸：归类 2.9 秒，没有新脸时 0.15 秒。新 CPU（VNNI/AMX）或 Intel 显卡、NPU 快很多。
Linux 上有 NVIDIA 显卡时，模型通过 ONNX Runtime + CUDA 运行（`KAIROPHOTO_ONNXRUNTIME_DIR`）：RTX 5090 上 CLIP 每秒约 2,900 张，CPU 是 166 张。

文件格式按文件头判断，不只看扩展名（手机常把 HEIC 存成 .jpg）。

## 构建（Windows，MSYS2 UCRT64）

```
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,sqlite3,libjpeg-turbo,libpng,libwebp,libheif,xxhash}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DKAIROPHOTO_OPENVINO_DIR=<openvino_toolkit_windows_2026.4.1>/runtime
cmake --build build
build/kp_tests.exe                # 测试
build/kp_tests.exe --bench 100000 # 10 万条记录下目录库各操作的耗时
build/kp_tests.exe --clip <models> # C++ 的分词和编码器对照 Python 的参考结果，以及推理速度
```

Linux 发布版：`tools/build_linux_release.sh`（在 Ubuntu 22.04 容器里构建）和 `tools/package_linux.sh`。

第三方：cpp-httplib（MIT）、TinyEXIF（BSD-2）在 `third_party/`；SQLite、libjpeg-turbo、libpng、libwebp、libheif + libde265；
OpenVINO（Apache 2.0，C 接口：它的 Windows 版用 MSVC 编译，这里用 MinGW）；模型 Chinese-CLIP（Apache 2.0）、
face-detection-retail-0004 / landmarks-regression-retail-0009 / face-reidentification-retail-0095（Apache 2.0）；地点数据 GeoNames（CC BY 4.0）。

KairoPhoto 本身：GNU AGPL-3.0（见 `LICENSE`），版权所有 © 2026 aisnote。按 AGPL 可以免费使用、修改、分发，商用也可以；
条件是：分发改过的版本，或者把改过的版本通过网络提供给别人用（例如做成在线相册服务），都必须以 AGPL 公开全部源代码。
不想受这些条件约束（例如放进闭源产品、做成不公开源代码的服务），可以购买**商业授权**：请在
[GitHub Issues](https://github.com/aisnote/kairophoto/issues) 联系。v0.6.0 及更早的版本以 MIT 发布，仍按 MIT。
贡献代码前请看 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 发布

```
bash tools/build_libheif.sh <work> <prefix>       # 只带解码器的 libheif.dll（libde265 + dav1d，LGPL；MSYS2 的 libheif 链接了 GPL 的 x265）
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DKAIROPHOTO_STATIC=ON       -DKAIROPHOTO_HEIF_DIR=<prefix> -DKAIROPHOTO_OPENVINO_DIR=<openvino_toolkit_windows_vc_mt_2026.4.1>/runtime
cmake --build build-release
OPENVINO=... MODELS=... HEIF=<prefix> bash tools/package.sh v0.2.0   # dist/kairophoto-win64-v0.2.0.zip
```

包里：kairophoto.exe（SQLite、libjpeg-turbo、libpng、libwebp、zlib、C++ 运行库都静态链接）、libheif.dll、OpenVINO 的
DLL（vc_mt 版：不需要 Visual C++ 运行库）、models\、许可证、get-ffmpeg.ps1（下载 LGPL 版 ffmpeg）。
