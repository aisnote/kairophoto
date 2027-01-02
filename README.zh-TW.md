# kairophoto

[简体中文](README.md) | 繁體中文 | [日本語](README.ja.md) | [English](README.en.md) · 產品頁：https://aisnote.github.io/kairophoto-app/?lang=tw

掃描照片和影片資料夾，建一個照片目錄（SQLite + WebP 縮圖），找出重複照片、螢幕截圖、自拍、非相機圖片和拍壞的照片，
按人臉把照片歸到每個人，按拍攝地點（離線反查城市）和事件整理，在區域網路網頁上瀏覽，把不要的移到你指定的垃圾桶資料夾（可以恢復）。

**原始檔案不會被修改。** 只有 `trash`（或網頁上的"移到垃圾桶"）會移動檔案，並且只移到你設定的垃圾桶資料夾，
保留原來在掃描目錄下的子路徑；`restore` 把它們放回原處。

## 用法

```
kairophoto config trash D:\PhotoTrash        # 先設定垃圾桶資料夾（刪除功能需要）
kairophoto scan D:\Photos E:\Phone            # 掃描（之後再掃只處理新增和改動的檔案；Ctrl+C 可中斷，下次接著掃）
kairophoto status                             # 數量、分組、各類標記
kairophoto serve                              # 啟動網頁，顯示帶存取權杖的網址，在區域網路任意裝置開啟
kairophoto serve --no-token                   # 網址不帶權杖（家裡的網路）：同一網路裡誰都能開啟、能移到垃圾桶
kairophoto dupes                              # 重複和相似組，每組推薦保留哪張
kairophoto query --suggest                    # 建議刪除的檔案及理由
kairophoto explain 123                        # 某個檔案為什麼被這樣分類
kairophoto trash 123 456 --dry-run            # 先預覽，再去掉 --dry-run 真正移動
kairophoto trash --suggested --dry-run        # 所有建議刪除的；確認後加 --yes
kairophoto restore 123                        # 從垃圾桶放回原處
kairophoto doctor                             # 檢查照片目錄、垃圾桶資料夾、ffmpeg、AI
kairophoto search 海邊的日落                   # 按畫面內容搜尋（中文或英文）
kairophoto ai                                 # 只做 AI 分析（scan 預設掃完就接著做；可中斷，再執行接著做）
kairophoto config device GPU                  # AI 用哪個裝置：CPU（預設）、GPU（Intel 顯示卡）、NPU、AUTO
kairophoto people                             # 人物：按人臉歸好的每個人（出現在兩張以上照片裡的）
kairophoto people name 12 媽媽                 # 給人物命名；people merge 12 34 合併；people hide 12 隱藏；people not <人臉編號> 去掉認錯的臉
kairophoto query --person 12                  # 某個人的照片
kairophoto events                             # 事件：同一時間段、同一地點拍的照片（至少 3 張）
kairophoto query --event 123 --sort oldest    # 一個事件裡的照片，按先後
kairophoto places                             # 拍攝地點；query --place Pleasanton / --country US
kairophoto card 12345                         # 小海報：30 個範本（旅行、電影、雜誌、畫廊、底片、東方、取色、字體、手帳、節日），預設用最配照片的一個（--list 看全部；--template 編號；--caption 文字；--no-place；--lang tw|ja|en；需要 KairoFrame）
kairophoto poster 12345                       # 新年海報：把一張照片做成 Happy New Year 小海報（--template night|red|palette|polaroid|blank|window；--caption 祝福語；--no-place；--lang tw|ja|en；需要 KairoFrame）
kairophoto journey --video 旅程.mp4            # 旅程影片：過去 5 年去過的地方做成地圖動畫（--years 10；--lang tw；--size 1080x1080）
```

旅程影片（`journey`，網頁上在「旅程影片」裡，那裡也能重新生成、改名、刪除做過的影片）：按時間一站站飛過去過的地方，顯示年份、地名、日期和幾張照片，最後是整條路線和統計；
直向 9:16（也可以方形、橫向），可以直接發社群媒體。常住地（每年拍照天數最多的地方，周圍 40 公里內）預設不出現在影片裡，
`--show-home` 才放進去；照片只用風景、場所類的（文件、卡片、螢幕、物品都不用），預設只用既沒偵測到人臉、也沒偵測到人（背影、遠處的人也算，用 `models/person` 的人物偵測模型）的照片，`--with-people` 才用有人的；某一站每張照片都有人時，裁出其中沒有人的部分來用；按一次次旅行來選：每年最大的那次旅行先進，一次旅行最多 8 站，5 年最多 16 站、10 年 24 站（`--max`）；`--all` 把所有站點都放進去，做成長影片；結尾有一句按足跡挑選的話（`--ending-style poetic|plain|playful|family|newyear`，`--ending 自己的話`，`none` 不要，`--ending-template star|letter|credits|numbers|newyear`，也可以自己做範本；`--endings` 列出可選的句子），網頁上可以單獨改結尾，不用重做整個影片；也可以讓 Claude Code 來寫（包裡帶 `journey-ending` skill，命令是 `kairophoto films`）；每站至少 10 張照片（`--min`，`--all` 時 1 張就算），附近有大城市時用城市名（「東京」而不是街區名）。背景音樂可選內建的 4 首（CC0，公有領域：`kairophoto journey --music list`）、自己的音樂檔案（`--music 檔案`，網頁上可以從手機選）或不要；
影片預設以一個轉動的地球開場，再落到地圖上（`--opening globe|twist|none`；`twist`：說是環遊世界，其實都在一個國家，只在真是這樣時可用），還可以在結尾後讓地圖合攏回地球（`--closing globe`）；這些按固定規則生成，不需要 AI 助手，網頁上可以單獨更換；想要更有創意的，可以讓 Claude Code 來寫（隨附的 `journey-opening` skill）。
飛往下一站和照片出現時有輕微音效（`--no-sounds` 關掉，CC0，來自 Kenney）。影片由
[KairoFrame](https://github.com/aisnote/kairoframe) 生成（需要另外安裝），地圖是 `models/world.json`（Natural Earth，公有領域，
`tools/make_world.py` 生成）。

每個命令都支援 `--json`（stdout 輸出一個 JSON 文件）和 `--data <目錄>`（照片目錄位置，Windows 預設 `%LOCALAPPDATA%\KairoPhoto`，
Linux 預設 `$XDG_DATA_HOME/KairoPhoto` 或 `~/.local/share/KairoPhoto`）。
結束代碼：0 成功，1 失敗，2 用法錯誤。

影片（以及 gif、bmp、tiff）需要 `ffmpeg` 和 `ffprobe`（Windows 上是 `.exe`）：放在 kairophoto 旁邊、它的 `ffmpeg` 子目錄裡，或在 PATH 上。

網頁支援簡體中文、繁體中文、日文和英文：預設跟隨瀏覽器的語言，可以在「篩選」裡切換。

## 辨識什麼

| 類別 / 標記 | 怎麼判斷 |
|---|---|
| 完全重複 | 檔案內容雜湊（xxh3-128）相同 |
| 相似 | 感知雜湊（pHash + dHash）接近；拍攝時間越近允許的差異越大（10 秒內的連拍最寬），螢幕截圖要求幾乎完全一樣 |
| 每組保留哪張 | 解析度不低於最大的 70% 中最清晰的；完全相同的保留路徑最短、最早的 |
| 螢幕截圖 | iOS 的螢幕截圖標記、檔名、或沒有相機資訊且是螢幕尺寸（JPG 排除 1080×1920 等常見匯出尺寸） |
| 自拍 | EXIF 鏡頭是前置攝像頭 |
| 非相機圖片 | 沒有相機資訊：從 App / 網上儲存的、轉發的、編輯過的 |
| 模糊 | 320 畫素下最清晰的那些 32×32 塊的拉普拉斯方差低於 450（iPhone 照片中位數約 2700） |
| 過暗 / 過曝 / 小圖 / 短影片 | 亮度、過曝畫素比例、長邊 < 640、影片 < 1.5 秒 |
| 建議刪除 | 每組裡不保留的；又暗又糊的；非常模糊的；不到 1.5 秒的影片 |
| 人物 | 人臉偵測（face-detection-retail-0004）找到人臉且 CLIP 不反對，或 CLIP 認為是人物（背影、遠處的人） |
| 風景 / 文件 / 美食 / 寵物 | Chinese-CLIP ViT-B/16 零樣本分類：和一組中文描述比較，屬於這一類的機率 ≥ 50% |
| 按畫面搜尋 | 文字和每張圖的 CLIP 向量的餘弦相似度，最相近的在前 |
| 不算人物 | 動漫、卡通、畫裡的人物：CLIP 認為是插畫的機率不低於人物的 |
| 人物（同一個人） | 人物照片按約 1600 畫素重新找人臉，按五個關鍵點對齊，face-reidentification-retail-0095 得到 256 維特徵；每張臉歸到最像的人（和此人平均臉的餘弦 ≥ 0.50），否則成為新的人；平均臉相似度 ≥ 0.60 的兩個人合併（兩個都有名字的不合並）。在 LFW 的 1042 張（80 人 + 300 個干擾）上測：歸到一起的臉 100% 正確，該在一起的 98.3% 在一起。你做的合併、"不是這個人"會被保留 |
| 地點 | GPS 位置 50 公里內最近的城鎮（GeoNames 1000 人以上的地方，約 17 萬個，離線），中文名優先 |
| 事件 | 相機照片按拍攝時間排列，間隔超過 6 小時、或換了地點且間隔超過 2 小時就分開；螢幕截圖和非相機圖片不算 |

## AI（OpenVINO）

AI 分析只讀照片目錄裡的縮圖，不碰原始檔案。模型放在 kairophoto 旁邊的 `models\`（或照片目錄目錄裡，或 `KAIROPHOTO_MODELS`）：
`clip\`（image.xml、text.xml、vocab.txt）、`face\`（三個 Open Model Zoo 模型）、`places.tsv`、`cities.tsv` 和 `world.json`。`tools/export_models.py` 生成前兩個
（需要 torch、transformers、openvino、nncf），`tools/make_places.py <geonames 目錄> <models 目錄> [OpenCC 的 TSCharacters.txt]` 生成地點表
（GeoNames 的 cities1000.zip、admin1CodesASCII.txt、countryInfo.txt）。

速度（Xeon E5-1650 v4，6 核，CPU）：CLIP 影象編碼約每秒 10 張（ViT-B/16 在這顆 CPU 上的上限：INT8 量化不更快，開啟超執行緒 +17%），
人臉偵測每秒 260 張；10 萬張約 3 小時，在背景做，掃描完就可以先看重複、螢幕截圖、模糊。人臉特徵（只對人物照片，要讀原圖）：
LFW 的小圖每秒 135 張，手機原圖主要花在解碼上。10 萬條記錄、3.3 萬張臉：歸類 2.9 秒，沒有新臉時 0.15 秒。新 CPU（VNNI/AMX）或 Intel 顯示卡、NPU 快很多。
Linux 上有 NVIDIA 顯示卡時，模型透過 ONNX Runtime + CUDA 執行（`KAIROPHOTO_ONNXRUNTIME_DIR`）：RTX 5090 上 CLIP 每秒約 2,900 張，CPU 是 166 張。

檔案格式按檔案頭判斷，不只看副檔名（手機常把 HEIC 存成 .jpg）。

## 建置（Windows，MSYS2 UCRT64）

```
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,sqlite3,libjpeg-turbo,libpng,libwebp,libheif,xxhash}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DKAIROPHOTO_OPENVINO_DIR=<openvino_toolkit_windows_2026.4.1>/runtime
cmake --build build
build/kp_tests.exe                # 測試
build/kp_tests.exe --bench 100000 # 10 萬條記錄下照片目錄各操作的耗時
build/kp_tests.exe --clip <models> # C++ 的分詞和編碼器對照 Python 的參考結果，以及推理速度
```

Linux 釋出版：`tools/build_linux_release.sh`（在 Ubuntu 22.04 容器裡建置）和 `tools/package_linux.sh`。

第三方：cpp-httplib（MIT）、TinyEXIF（BSD-2）在 `third_party/`；SQLite、libjpeg-turbo、libpng、libwebp、libheif + libde265；
OpenVINO（Apache 2.0，C 介面：它的 Windows 版用 MSVC 編譯，這裡用 MinGW）；模型 Chinese-CLIP（Apache 2.0）、
face-detection-retail-0004 / landmarks-regression-retail-0009 / face-reidentification-retail-0095（Apache 2.0）；地點資料 GeoNames（CC BY 4.0）。

KairoPhoto 本身：GNU AGPL-3.0（見 `LICENSE`），版權所有 © 2026 aisnote。按 AGPL 可以免費使用、修改、分發，商用也可以；
條件是：分發改過的版本，或者把改過的版本透過網路提供給別人用（例如做成線上相簿服務），都必須以 AGPL 公開全部原始碼。
不想受這些條件約束（例如放進閉源產品、做成不公開原始碼的服務），可以購買**商業授權**：請在
[GitHub Issues](https://github.com/aisnote/kairophoto/issues) 聯絡。v0.6.0 及更早的版本以 MIT 釋出，仍按 MIT。
貢獻程式碼前請看 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 釋出

```
bash tools/build_libheif.sh <work> <prefix>       # 只帶解碼器的 libheif.dll（libde265 + dav1d，LGPL；MSYS2 的 libheif 連結了 GPL 的 x265）
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DKAIROPHOTO_STATIC=ON       -DKAIROPHOTO_HEIF_DIR=<prefix> -DKAIROPHOTO_OPENVINO_DIR=<openvino_toolkit_windows_vc_mt_2026.4.1>/runtime
cmake --build build-release
OPENVINO=... MODELS=... HEIF=<prefix> bash tools/package.sh v0.2.0   # dist/kairophoto-win64-v0.2.0.zip
```

包裡：kairophoto.exe（SQLite、libjpeg-turbo、libpng、libwebp、zlib、C++ 執行階段程式庫都靜態連結）、libheif.dll、OpenVINO 的
DLL（vc_mt 版：不需要 Visual C++ 執行階段程式庫）、models\、授權條款、get-ffmpeg.ps1（下載 LGPL 版 ffmpeg）。
