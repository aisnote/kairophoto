# kairophoto

[简体中文](README.md) | [繁體中文](README.zh-TW.md) | 日本語 | [English](README.en.md) · 製品ページ：https://aisnote.github.io/kairophoto-app/?lang=ja

写真と動画のフォルダーをスキャンしてカタログ（SQLite + WebP のサムネイル）を作ります。重複した写真、スクリーンショット、自撮り、
カメラ以外の画像、失敗した写真を見つけ、写っている人（顔）、撮影場所（オフラインで町名を検索）、イベントごとに整理します。
家のネットワークのウェブページで見られ、いらないものは指定したゴミ箱フォルダーへ移せます（元に戻せます）。

**元のファイルは決して変更しません。** ファイルを移動するのは `trash`（またはウェブページの「ゴミ箱へ移動」）だけで、移動先は
設定したゴミ箱フォルダーだけです。スキャンしたフォルダーの下の階層はそのまま残り、`restore` で元の場所に戻ります。

## 使い方

```
kairophoto config trash D:\PhotoTrash        # 最初にゴミ箱フォルダーを設定（削除に必要）
kairophoto scan D:\Photos E:\Phone            # スキャン（次からは新しいものと変わったものだけ。Ctrl+C で中断、次回は続きから）
kairophoto status                             # 件数、グループ、タグ
kairophoto serve                              # ウェブページを開始。アクセストークン付きのアドレスを表示し、家のどの機器でも開ける
kairophoto serve --no-token                   # トークンなしのアドレス（家のネットワーク用）：同じネットワークの誰でも開け、ゴミ箱へ移せる
kairophoto dupes                              # 重複と類似のグループ、それぞれ残すことをすすめる 1 枚
kairophoto query --suggest                    # 削除候補とその理由
kairophoto explain 123                        # あるファイルがなぜそう分類されたか
kairophoto trash 123 456 --dry-run            # まず試し、--dry-run を外すと実際に移動
kairophoto trash --suggested --dry-run        # 削除候補すべて。確認したら --yes を付ける
kairophoto restore 123                        # ゴミ箱から元の場所に戻す
kairophoto doctor                             # カタログ、ゴミ箱フォルダー、ffmpeg、AI を確認
kairophoto search 雪山                         # 写っているもので検索（中国語か英語。漢字の言葉なら日本語でも）
kairophoto ai                                 # AI の分析だけを行う（通常は scan のあとに続けて行う。中断でき、続きから再開）
kairophoto config device GPU                  # AI を動かす装置：CPU（標準）、GPU（Intel のグラフィックス）、NPU、AUTO
kairophoto people                             # 人物：顔でまとめた人（2 枚以上の写真に写っている人）
kairophoto people name 12 お母さん             # 名前を付ける。people merge 12 34 で統合、people hide 12 で非表示、people not <顔の番号> で間違った顔を外す
kairophoto query --person 12                  # ある人の写真
kairophoto events                             # イベント：近い時間に同じ場所で撮った写真（3 枚以上）
kairophoto query --event 123 --sort oldest    # ひとつのイベントの写真を撮影順に
kairophoto places                             # 撮影場所。query --place Pleasanton / --country US
kairophoto card 12345                         # ポスター：30 種類のデザイン（旅、映画、雑誌、ギャラリー、フィルム、和と東洋、写真の色、文字、手帳、お祝い）。標準では写真にいちばん合うもの（--list で一覧、--template 番号、--caption 文字、--no-place、--lang ja。KairoFrame が必要）
kairophoto poster 12345                       # 年賀ポスター：1 枚の写真を Happy New Year のポスターに（--template night|red|palette|polaroid|blank|window、--caption 言葉、--no-place、--lang ja。KairoFrame が必要）
kairophoto journey --video tabi.mp4           # 旅の動画：過去 5 年に訪れた場所を地図のアニメーションに（--years 10、--lang ja、--size 1080x1080）
```

旅の動画（`journey`、ウェブページでは「旅の動画」。作った動画の作り直し、名前の変更、削除もそこでできます）：訪れた場所を時間の順に飛び、年、地名、日付、数枚の写真を見せ、最後に全体の
ルートと合計を出します。縦 9:16（正方形と横も可）で、そのまま SNS に投稿できます。住んでいる場所（毎年いちばん多くの日に撮影した
場所と、その周り 40 km）は、`--show-home` を付けないかぎり出ません。使うのは風景と場所の写真だけです（書類、カード、画面、物は
使いません）。標準では、顔も人も検出されなかった写真だけを使い（後ろ姿や遠くの人も、`models/person` の人物検出モデルで調べます）、
`--with-people` を付けると人の写った写真も使います。場所は旅ごとに選びます。毎年いちばん大きな旅から入れ、ひとつの旅は 8 か所まで、
5 年で最大 16 か所、10 年で 24 か所です（`--max`）。`--all` を付けるとすべての場所を入れた長い動画になります。最後には、旅の足あとに合わせて選んだひとことが入ります（`--ending-style poetic|plain|playful|family|newyear`、自分の言葉は `--ending 文字`、`none` で数字だけ、`--ending-template star|letter|credits|numbers|newyear`、自作のものも可。`--endings` で候補を表示）。ウェブページでは、動画全体を作り直さずに結びだけを変えられます。Claude Code に書いてもらうこともできます（付属の `journey-ending` スキルと `kairophoto films` コマンド）。1 か所には 10 枚以上の写真が必要で（`--min`、`--all` では 1 枚から）、近くに大きな都市があればその
名前を使います（町名ではなく「東京」）。音楽は、付属の 4 曲（CC0、パブリックドメイン：`--music list`）、自分のファイル
（`--music ファイル`、ウェブページではスマホから選択）、または音楽なし。移動と写真には小さな効果音が付きます（`--no-sounds` で
オフ。CC0、Kenney 作）。動画は、回る地球が地図へ降りていくオープニングで始まり（`--opening globe|twist|none`。`twist` は「世界一周」のはずが
実は一つの国だった、というもので、本当にそうなるときだけ使えます）、最後に地図が地球へ戻る締めくくりも付けられます（`--closing globe`）。どちらも決まった規則で
作られ、AI アシスタントは不要です。ウェブページでそこだけ変えられます。もっと工夫したいときは Claude Code が書きます（同梱の `journey-opening` skill）。動画は [KairoFrame](https://github.com/aisnote/kairoframe) が作ります（別にインストールが必要）。地図は
`models/world.json` です（Natural Earth、パブリックドメイン。`tools/make_world.py` で作成）。

どのコマンドにも `--json`（標準出力に JSON をひとつ）と `--data <フォルダー>`（カタログの場所。標準は Windows では
`%LOCALAPPDATA%\KairoPhoto`、Linux では `$XDG_DATA_HOME/KairoPhoto` か `~/.local/share/KairoPhoto`）が付けられます。
終了コード：0 成功、1 失敗、2 使い方の誤り。

動画（と gif、bmp、tiff）には `ffmpeg` と `ffprobe` が必要です。kairophoto の隣、その中の `ffmpeg` フォルダー、または PATH に
置いてください。

ウェブページは日本語、英語、中国語（簡体字・繁体字）で使えます。標準ではブラウザーの言語になり、ページの「絞り込み」で変えられます。

## 何を見分けるか

| 分類・タグ | 判定のしかた |
|---|---|
| 完全な重複 | ファイルの中身のハッシュ（xxh3-128）が同じ |
| 類似 | 知覚ハッシュ（pHash + dHash）が近い。撮影時刻が近いほど大きな違いを許し（10 秒以内の連写がいちばん広い）、スクリーンショットはほぼ同じであることが必要 |
| どれを残すか | 最大の解像度の 70% 以上のもののうち、いちばん鮮明なもの。完全に同じものは、パスがいちばん短く古いもの |
| スクリーンショット | iOS のスクリーンショットの印、ファイル名、またはカメラの情報がなく画面のサイズであること（JPG では 1080×1920 などよくある書き出しサイズを除く） |
| 自撮り | EXIF のレンズが前面カメラ |
| カメラ以外の画像 | カメラの情報がない：アプリやウェブから保存、転送、編集したもの |
| ぼやけ | 320 px で、いちばん鮮明な 32×32 の部分のラプラシアン分散が 450 未満（iPhone の写真の中央値は約 2700） |
| 暗すぎ・露出オーバー・小さい画像・短い動画 | 明るさ、白飛びの割合、長辺が 640 未満、動画が 1.5 秒未満 |
| 削除候補 | 各グループで残さないもの、暗くてぼやけたもの、ひどくぼやけたもの、1.5 秒未満の動画 |
| 人物 | 顔検出（face-detection-retail-0004）が顔を見つけ、CLIP が反対しない、または CLIP が人物と判断（後ろ姿、遠くの人） |
| 風景・書類・料理・ペット | Chinese-CLIP ViT-B/16 のゼロショット分類：中国語の説明文の組と比べ、その分類の確率が 50% 以上 |
| 内容で検索 | 文字と各画像の CLIP ベクトルのコサイン類似度。近いものから順に |
| 人物に数えないもの | アニメ、漫画、絵の中の人：CLIP によるイラストの確率が人物の確率以上のもの |
| 人物（同じ人） | 人物の写真を約 1600 px で調べ直し、5 つの特徴点で位置を合わせ、face-reidentification-retail-0095 で 256 次元の特徴を得る。それぞれの顔をいちばん似た人に入れ（その人の平均の顔とのコサインが 0.50 以上）、なければ新しい人とする。平均の顔が 0.60 以上似ている 2 人は統合する（両方に名前があれば統合しない）。LFW の 1042 枚（80 人 + 無関係な 300 枚）で測定：まとめた顔は 100% 正しく、まとまるべきものの 98.3% がまとまった。手で行った統合と「この人ではない」は残る |
| 場所 | GPS の位置から 50 km 以内でいちばん近い町（GeoNames の人口 1000 人以上の場所、約 17 万、オフライン） |
| イベント | カメラの写真を撮影順に並べ、6 時間より長く空くか、場所が変わって 2 時間より長く空いたところで分ける。スクリーンショットとカメラ以外の画像は入れない |

## AI（OpenVINO）

AI の分析はカタログのサムネイルだけを読み、元のファイルには触れません。モデルは kairophoto の隣の `models`（またはカタログの
フォルダー、`KAIROPHOTO_MODELS`）に置きます：`clip`（image.xml、text.xml、vocab.txt）、`face`（Open Model Zoo の 3 つのモデル）、
`places.tsv`、`cities.tsv`、`world.json`。最初の 2 つは `tools/export_models.py` で（torch、transformers、openvino、nncf が必要）、
場所の表は `tools/make_places.py <geonames のフォルダー> <models フォルダー> [OpenCC の TSCharacters.txt]` で作ります（GeoNames の
cities1000.zip、admin1CodesASCII.txt、countryInfo.txt から）。

速さ（Xeon E5-1650 v4、6 コア、CPU）：CLIP の画像エンコードは毎秒約 10 枚（この CPU での ViT-B/16 の限界。INT8 量子化でも速くならず、
ハイパースレッディングで +17%）、顔検出は毎秒 260 枚。10 万枚で約 3 時間ですが、バックグラウンドで進むので、重複、スクリーンショット、
ぼやけはスキャンが終わればすぐに見られます。顔の特徴（人物の写真だけ、元の画像を読む）は、LFW の小さな画像で毎秒 135 枚。スマホの
元画像では、ほとんどの時間がデコードにかかります。10 万件、3.3 万の顔で、グループ分けは 2.9 秒、新しい顔がなければ 0.15 秒です。
新しい CPU（VNNI/AMX）や Intel のグラフィックス、NPU ではずっと速くなります。Linux で NVIDIA の GPU があれば、ONNX Runtime + CUDA で
動きます（`KAIROPHOTO_ONNXRUNTIME_DIR`）：RTX 5090 で CLIP は毎秒約 2,900 枚、CPU では 166 枚です。

ファイルの種類は、拡張子だけでなくヘッダーで判断します（スマホは HEIC を .jpg として保存することがよくあります）。

## ビルド（Windows、MSYS2 UCRT64）

```
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,sqlite3,libjpeg-turbo,libpng,libwebp,libheif,xxhash}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DKAIROPHOTO_OPENVINO_DIR=<openvino_toolkit_windows_2026.4.1>/runtime
cmake --build build
build/kp_tests.exe                # テスト
build/kp_tests.exe --bench 100000 # 10 万件でのカタログの各操作の時間
build/kp_tests.exe --clip <models> # C++ のトークナイザーとエンコーダーを Python の結果と比べ、推論の速さを測る
```

Linux のリリース版：`tools/build_linux_release.sh`（Ubuntu 22.04 のコンテナーの中でビルド）と `tools/package_linux.sh`。

サードパーティ：cpp-httplib（MIT）と TinyEXIF（BSD-2）は `third_party/` に。SQLite、libjpeg-turbo、libpng、libwebp、
libheif + libde265。OpenVINO（Apache 2.0、C API：Windows 版は MSVC でビルドされ、このプロジェクトは MinGW を使うため）。モデルは
Chinese-CLIP（Apache 2.0）、face-detection-retail-0004 / landmarks-regression-retail-0009 / face-reidentification-retail-0095
（Apache 2.0）。場所のデータは GeoNames（CC BY 4.0）。

KairoPhoto 自体：GNU AGPL-3.0（`LICENSE` を参照）、Copyright © 2026 aisnote。AGPL のもとで、商用も含めて無料で使い、変更し、配布
できます。ただし、変更した版を配布する場合や、ネットワークを通じて他の人に使わせる場合（オンラインの写真サービスなど）は、すべての
ソースコードを AGPL で公開する必要があります。この条件なしで使いたい場合（非公開の製品やサービスに組み込むなど）は、
**商用ライセンス**があります：[GitHub Issues](https://github.com/aisnote/kairophoto/issues) でご相談ください。v0.6.0 以前は MIT で
公開されており、そのまま MIT です。コードを提供する前に [CONTRIBUTING.md](CONTRIBUTING.md) をお読みください。

## リリース

```
bash tools/build_libheif.sh <work> <prefix>       # デコーダーだけの libheif.dll（libde265 + dav1d、LGPL。MSYS2 の libheif は GPL の x265 にリンクしている）
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DKAIROPHOTO_STATIC=ON       -DKAIROPHOTO_HEIF_DIR=<prefix> -DKAIROPHOTO_OPENVINO_DIR=<openvino_toolkit_windows_vc_mt_2026.4.1>/runtime
cmake --build build-release
OPENVINO=... MODELS=... HEIF=<prefix> bash tools/package.sh v0.2.0   # dist/kairophoto-win64-v0.2.0.zip
```

パッケージの中身：kairophoto.exe（SQLite、libjpeg-turbo、libpng、libwebp、zlib、C++ ランタイムは静的リンク）、libheif.dll、OpenVINO の
DLL（vc_mt 版：Visual C++ ランタイムは不要）、models\、ライセンス、get-ffmpeg.ps1（LGPL 版の ffmpeg をダウンロード）。
