# kairophoto

扫描照片和视频文件夹，建一个目录库（SQLite + WebP 缩略图），找出重复照片、截图、自拍、非相机图片和拍坏的照片，
在内网网页上浏览，把不要的移到你指定的回收站目录（可以恢复）。

**原始文件不会被修改。** 只有 `trash`（或网页上的"移到回收站"）会移动文件，并且只移到你设置的回收站目录，
保留原来在扫描目录下的子路径；`restore` 把它们放回原处。

## 用法

```
kairophoto config trash D:\PhotoTrash        # 先设置回收站目录（删除功能需要）
kairophoto scan D:\Photos E:\Phone            # 扫描（之后再扫只处理新增和改动的文件；Ctrl+C 可中断，下次接着扫）
kairophoto status                             # 数量、分组、各类标记
kairophoto serve                              # 启动网页，打印带访问令牌的地址，在内网任意设备打开
kairophoto dupes                              # 重复和相似组，每组推荐保留哪张
kairophoto query --suggest                    # 建议删除的文件及理由
kairophoto explain 123                        # 某个文件为什么被这样分类
kairophoto trash 123 456 --dry-run            # 先预览，再去掉 --dry-run 真正移动
kairophoto trash --suggested --dry-run        # 所有建议删除的；确认后加 --yes
kairophoto restore 123                        # 从回收站放回原处
kairophoto doctor                             # 检查目录库、回收站目录、ffmpeg
```

每个命令都支持 `--json`（stdout 输出一个 JSON 文档）和 `--data <目录>`（目录库位置，默认 `%LOCALAPPDATA%\KairoPhoto`）。
退出码：0 成功，1 失败，2 用法错误。

视频（以及 gif、bmp、tiff）需要 `ffmpeg.exe` 和 `ffprobe.exe`：放在 kairophoto 旁边、它的 `ffmpeg\` 子目录里，或在 PATH 上。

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

文件格式按文件头判断，不只看扩展名（手机常把 HEIC 存成 .jpg）。

## 构建（Windows，MSYS2 UCRT64）

```
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,sqlite3,libjpeg-turbo,libpng,libwebp,libheif,xxhash}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/kp_tests.exe                # 测试
build/kp_tests.exe --bench 100000 # 10 万条记录下目录库各操作的耗时
```

第三方：cpp-httplib（MIT）、TinyEXIF（BSD-2）在 `third_party/`；SQLite、libjpeg-turbo、libpng、libwebp、libheif + libde265。
发布前要自己编一个只带 libde265 解码的 libheif（MSYS2 的 libheif 链接了 GPL 的 x265）。
