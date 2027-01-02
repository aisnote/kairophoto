// node make_lang.js <OpenCC's dictionaries> <models/places.tsv>
// node make_lang.js ... --page <the product page, kairophoto-app/index.html>: its Traditional Chinese too
// Writes src/web/lang_tw.js (Traditional Chinese, Taiwan's wording, of every text in the source) with OpenCC's tables
// (Apache-2.0, https://github.com/BYVoid/OpenCC: STCharacters, STPhrases, TWPhrases*, TWVariants, JPVariants), and says which
// texts lack a Japanese one in src/web/lang_ja.js. Run it after changing any Chinese text. Exit code 1: something is missing.
// and README.zh-TW.md from README.md.
const fs = require("fs"), path = require("path"), ROOT = path.join(__dirname, ".."), [, , OCC, PLACES] = process.argv;
const read = f => fs.readFileSync(path.join(ROOT, f), "utf8").split("\r\n").join("\n"), HAN = /[㐀-鿿]/;

// ---------------------------------------------------------------- OpenCC: longest phrase first, in three rounds
const table = (...names) => { const m = new Map(); for (const n of names) for (const l of fs.readFileSync(path.join(OCC, n + ".txt"), "utf8").split(/\r?\n/)) { const [a, b] = l.split("\t"); if (b && a[0] !== "#") m.set(a, b.split(" ")[0]); } return m; };
// Taiwan's words where OpenCC has none or another one than the page needs: by the simplified text, before all else
const OWN = { "回收站目录": "垃圾桶資料夾", "回收站": "垃圾桶", "视频": "影片", "高清图": "高畫質圖片", "高清": "高畫質", "模板": "範本", "后台": "背景", "目录信息": "目錄資訊", "信息": "資訊", "文档": "文件", "文件夹": "資料夾", "文件": "檔案", "硬盘": "硬碟", "磁盘": "磁碟", "字节": "位元組", "加载": "載入", "搜索": "搜尋", "搜照片": "搜尋照片",
  "屏幕": "螢幕", "电脑": "電腦", "网址": "網址", "镜头": "鏡頭", "社交媒体": "社群媒體", "运行": "執行", "源代码": "原始碼", "自定义": "自訂", "设置": "設定", "释放": "釋放", "相册": "相簿", "拍立得": "拍立得", "登机牌": "登機證", "手账": "手帳", "胶片": "底片", "底片": "負片", "取色": "取色", "截图": "螢幕截圖", "宠物": "寵物", "胶带": "膠帶", "默认": "預設", "重复": "重複", "人脸": "人臉", "只用": "只用", "台电脑": "台電腦", "这台": "這台", "舞台": "舞台", "窗台": "窗台", "只借": "只借", "只为": "只為", "一只": "一隻", "它只": "牠只", "坐标": "座標", "信号": "訊號", "屋里": "屋裡", "里面": "裡面", "打开": "開啟", "登录": "登入", "通过": "透過", "质量": "品質", "清晰度": "清晰度", "亮度": "亮度", "音乐": "音樂", "分享": "分享", "网页": "網頁", "页面": "頁面", "程序": "程式", "链接": "連結", "窗口": "窗口", "消息": "消息", "相机参数条": "相機參數列", "展签": "展示標籤", "便签": "便利貼", "字体": "字體", "只读或": "唯讀或", "文件名": "檔名", "在后台": "在背景", "顶部": "頂端", "原文件": "原始檔案", "拖动": "拖曳", "竖屏": "直向", "横屏": "橫向", "渐变": "漸層", "烟花": "煙火", "打印带": "顯示帶", "打印": "顯示", "朋友圈、小红书、抖音、Instagram": "到 Instagram、Threads、TikTok", "扫二维码": "掃描 QR Code", "二维码": "QR Code", "会话": "工作階段", "移动硬盘": "外接硬碟", "整个盘": "整個磁碟", "同一个盘": "同一個磁碟", "访问令牌": "存取權杖", "令牌": "權杖", "内网": "區域網路", "地址": "網址", "许可证": "授權條款", "构建": "建置", "查找": "尋找", "示例": "範例", "下载包": "下載檔", "包里带的": "隨附的", "包里的": "隨附的", "AI 编程助手": "AI 程式助手", "运行库": "執行階段程式庫", "识别": "辨識", "目录库": "照片目錄", "退出码": "結束代碼", "人脸检测": "人臉偵測", "检测": "偵測", "导出": "匯出", "人海里": "人海裡", "它的尾巴": "牠的尾巴", "它却等": "牠卻等", "它不懂": "牠不懂", "它什么都没说": "牠什麼都沒說", "它停了": "牠停了", "它看了我们": "牠看了我們", "它们不知道": "牠們不知道", "它负责": "牠負責", "在它的世界": "在牠的世界", "像它一样": "像牠一樣" };
const st = table("STCharacters", "STPhrases"), tw = table("TWPhrases", "TWPhrasesIT", "TWPhrasesOther"), va = table("TWVariants"), jp = table("JPVariants");
for (const k in OWN) st.set(k, "\u0001" + [...OWN[k]].join("\u0002") + "\u0001");           // kept from the later rounds
const round = (m, s, cut) => { let o = ""; const c = [...s]; for (let i = 0; i < c.length;) { let n = Math.min(16, c.length - i), hit; for (; n > 0; n--) { hit = m.get(c.slice(i, i + n).join("")); if (hit !== undefined) break; } if (hit === undefined) { n = 1; hit = c[i]; } if (cut) cut.push([c.slice(i, i + n).join(""), hit]); o += hit; i += n; } return o; };
const clean = s => s.replace(/[\u0001\u0002]/g, ""), full = s => clean(round(va, round(tw, round(st, s))).replace(/臺/g, "台"));

// ---------------------------------------------------------------- the texts in the source
function literal(s, p) {          // a string at p: its text, with ${...} as {0}, {1}
  const q = s[p]; if (!'"`\''.includes(q)) return null;
  let o = "", n = 0, k = p + 1;
  while (s[k] !== q) {
    if (s[k] === "\\") { o += JSON.parse('"' + (s[k + 1] === "`" || s[k + 1] === "'" ? s[k + 1] : s[k] + s[k + 1]) + '"'); k += 2; continue; }
    if (q === "`" && s[k] === "$" && s[k + 1] === "{") { let d = 1; k += 2; while (d) { if (s[k] === "`" || s[k] === '"') { k = literal(s, k).end; continue; } if (s[k] === "{") d++; if (s[k] === "}") d--; k++; } o += "{" + n++ + "}"; continue; }
    o += s[k++];
  }
  return { text: o, end: k + 1 };
}
const texts = new Set(), bare = s => s.replace(/^\s*\/\/.*$/gm, "").replace(/([;{},)])\s*\/\/ .*$/gm, "$1");
const page = read("src/web/index.html"), script = page.slice(page.indexOf("<script>"));
// every string with Chinese in it, of the scripts; the rest of the page: its text and titles
for (const s of [script, read("src/web/card.js"), read("src/web/ending.js"), read("src/web/journey.html").split("<script>").slice(1).join("")]) {
  const b = bare(s); let p = 0;
  const walk = (b, from, to) => { for (let k = from; k < to; k++) if ('"`\''.includes(b[k])) { if (b[k] === "'" && /\w/.test(b[k - 1] || "")) continue; let l; try { l = literal(b, k); } catch (e) { continue; } if (!l || l.end > to + 1) continue; const inner = b.slice(k + 1, l.end - 1);
    if (b[k] === "`" && inner.includes("${")) { const call = /\b(T|t)\($/.test(b.slice(Math.max(0, k - 8), k)); if (call && HAN.test(l.text)) texts.add(l.text); walk2(inner); } else if (HAN.test(l.text)) texts.add(l.text); k = l.end - 1; } };
  const walk2 = t => { for (let k = 0; k < t.length; k++) if (t[k] === "$" && t[k + 1] === "{") { let d = 1, a = k + 2; k += 2; while (d && k < t.length) { if (t[k] === "`" || t[k] === '"') { k = literal(t, k).end; continue; } if (t[k] === "{") d++; if (t[k] === "}") d--; k++; } walk(t, a, k - 1); k--; } };
  walk(b, p, b.length);
}
const body = page.slice(page.indexOf("<body>"), page.indexOf("<script>"));
for (const m of body.matchAll(/>([^<>]+)</g)) if (HAN.test(m[1])) texts.add(m[1].trim());
for (const m of body.matchAll(/(?:title|placeholder)="([^"]+)"/g)) if (HAN.test(m[1]) && !/Language/.test(m[1])) texts.add(m[1]);
for (const l of fs.readFileSync(path.join(path.dirname(PLACES), "music", "music.tsv"), "utf8").split(/\r?\n/)) { const f = l.split("\t"); if (l[0] !== "#" && f.length > 4) { texts.add(f[2]); texts.add(f[4]); } }
for (const x of ["中文", "简体中文", "繁體中文", "日本語", "保存", "年賀"]) texts.delete(x);

const text = {}; for (const s of [...texts].sort()) text[s] = full(s).replace(/“/g, "「").replace(/”/g, "」");

// ---------------------------------------------------------------- for what is not fixed (the lines, the places): characters, and the phrases that the lines need
let chars = ""; const one = new Map();
for (const a of new Set([...st.keys(), ...va.keys()])) if ([...a].length === 1) { const b = full(a); if (b !== a && [...b].length === 1) { chars += a + b; one.set(a, b); } }
const byChar = s => [...s].map(c => one.get(c) || c).join(""), lines = [];
for (const f of ["src/core/wishes.cpp", "src/core/everyday.cpp", "src/core/endings.cpp", "src/core/bookends.cpp"]) for (const m of bare(read(f)).matchAll(/"((?:[^"\\]|\\.)*)"/g)) if (HAN.test(m[1]) && m[1].length > 6) lines.push(m[1]);
const phrases = new Map(Object.entries(OWN).filter(([a, b]) => byChar(a) !== b && lines.some(l => l.includes(a))));
for (const l of lines) { const cut = []; round(st, l, cut); for (const [a] of cut) if ([...a].length > 1 && full(a) !== byChar(a)) phrases.set(a, full(a)); }
const longest = () => Math.max(2, ...[...phrases.keys()].map(k => k.length));
const quick = s => { let o = ""; for (let i = 0; i < s.length;) { let n = Math.min(longest(), s.length - i); for (; n > 1; n--) if (phrases.has(s.substr(i, n))) break; if (n > 1) { o += phrases.get(s.substr(i, n)); i += n; } else { o += one.get(s[i]) || s[i]; i++; } } return o; };
let wrong = 0;
for (const l of lines) if (quick(l) !== full(l)) { wrong++; console.log("the short tables give another text: " + quick(l) + " / " + full(l)); }
// in the names of places these stay, or turn into another character than in sentences
const inPlaces = "里里采采岳岳郁郁咸咸斗斗于于朴朴范范岩岩干干杰杰棱棱冲沖征征";
let japanese = ""; for (const [a, b] of jp) if ([...a].length === 1 && [...b].length === 1) japanese += a + b;

// ---------------------------------------------------------------- the countries, by their English names in places.tsv
const names = { tw: new Intl.DisplayNames(["zh-Hant-TW"], { type: "region" }), ja: new Intl.DisplayNames(["ja"], { type: "region" }) };
const LANDS = { HK: ["香港", "香港"], MO: ["澳門", "マカオ"], US: ["美國", "アメリカ"], CN: ["中國", "中国"], TW: ["台灣", "台湾"] }, lands = [];
for (const l of fs.readFileSync(PLACES, "utf8").split("\n")) { if (!l.startsWith("#")) break; const [h, cc, en] = l.split("\t"); if (h !== "#C") continue; let a = LANDS[cc]; if (!a) { try { a = [names.tw.of(cc), names.ja.of(cc)]; } catch (e) { continue; } } if (a[0] !== cc && !/[=|"]/.test(en + a)) lands.push([en, ...a].join("=")); }

const q = s => JSON.stringify(s);
fs.writeFileSync(path.join(ROOT, "src/web/lang_tw.js"), `// lang_tw.js — made by tools/make_lang.js with OpenCC's tables (Apache-2.0): do not edit. text: the source's texts in
// Traditional Chinese; chars and phrases: simplified to traditional, for the rest; japanese: traditional to Japan's forms; places: other characters in the
// names of places;
// lands: countries (English=Taiwan's=Japanese). lang.cpp reads the quoted tables too: one a line.
const LANG_TW = {
chars: ${q(chars)},
japanese: ${q(japanese)},
places: ${q(inPlaces)},
phrases: ${q([...phrases].map(x => x.join("=")).join("|"))},
lands: ${q(lands.join("|"))},
text: {
${Object.entries(text).map(([a, b]) => q(a) + ": " + q(b)).join(",\n")}
}};
`);
// ---------------------------------------------------------------- the documents
const quotes = s => s.replace(/“/g, "「").replace(/”/g, "」");
// commands stay as they are typed: the catalogue keeps its places in simplified Chinese
const readme = quotes(full(read("README.md"))).replace("簡體中文 | [繁體中文](README.zh-TW.md)", "[简体中文](README.md) | 繁體中文").replace("query --place 普萊森頓", "query --place Pleasanton").replace("kairophoto-app/\n", "kairophoto-app/?lang=tw\n").replace("--lang en；--size", "--lang tw；--size");
fs.writeFileSync(path.join(ROOT, "README.zh-TW.md"), readme);
const pageAt = process.argv.indexOf("--page");
if (pageAt > 0) {
  const file = process.argv[pageAt + 1]; let s = fs.readFileSync(file, "utf8").split("\r\n").join("\n"), o = "", n = 0;
  const element = (s, from, lang) => { const re = new RegExp("<(\\w+)([^<>]*) data-l=\"" + lang + "\"([^<>]*)>", "g"); re.lastIndex = from; const m = re.exec(s); if (!m) return null; let d = 1, e; const t = new RegExp("<(/?)" + m[1] + "\\b[^<>]*>", "g"); t.lastIndex = re.lastIndex; while (d && (e = t.exec(s))) d += e[1] ? -1 : 1; return { at: m.index, end: t.lastIndex, tag: m[1], a: m[2], b: m[3], inner: s.slice(re.lastIndex, e.index) }; };
  for (let m; (m = element(s, 0, "tw"));) s = s.slice(0, m.at).replace(/\n\s*$/, "") + s.slice(m.end);
  for (let p = 0, m; ; p = m.end, n++) { m = element(s, p, "zh"); if (!m) { o += s.slice(p); break; } const line = s.slice(s.lastIndexOf("\n", m.at) + 1, m.at); o += s.slice(p, m.end) + (/^\s*$/.test(line) ? "\n" + line : "") + "<" + m.tag + m.a + " data-l=\"tw\"" + m.b + ">" + quotes(full(m.inner)) + "</" + m.tag + ">"; }
  fs.writeFileSync(file, o); console.log(n + " texts of the page");
}
const JA = new Function(read("src/web/lang_ja.js") + ";return LANG_JA")();
const none = Object.keys(text).filter(k => !(k in JA)), old = Object.keys(JA).filter(k => HAN.test(k) && !(k in text));
const holes = s => (s.match(/\{\d\}|\$1/g) || []).sort().join(), odd = Object.keys(JA).filter(k => holes(k) !== holes(JA[k]));
console.log(`${Object.keys(text).length} texts, ${chars.length / 2} characters, ${phrases.size} phrases, ${lands.length} countries`);
if (none.length) console.log("no Japanese:\n  " + none.map(q).join("\n  "));
if (old.length) console.log("no longer used:\n  " + old.map(q).join("\n  "));
if (odd.length) console.log("other things filled in:\n  " + odd.map(q).join("\n  "));
process.exit(none.length || odd.length || wrong ? 1 : 0);
