// card.js — the small posters: a photo in one of many templates. The same code lays a poster out in the page (at once, for
// the preview) and in KairoFrame (the picture that is saved: card.html, twice the size). A template draws on a page 1080
// wide; the photo is always whole, and no word stands on it.
//   KC.list: [{id, cat, zh, en}]; KC.cats; KC.rank(d): the templates, the best suited to the photo first
//   KC.data(info, palette): what the templates draw from; KC.mount(el, id, d, width): draws into el; KC.final(el, id, d)
const KC = (() => {
  "use strict";
  const FAMILY = ["song", "hei", "brush", "xing", "xiaowei", "longcang", "kai", "bodoni", "bodoni-i", "corm", "corm-i", "arch", "anton", "mono", "pen"];
  // the other languages' typefaces under the same names (tools/make_fonts.py)
  const OWN = { tw: { song: "song-tc", hei: "hei-tc", kai: "kai-tc", brush: "brush-tc", xing: "kai-tc", xiaowei: "xiaowei-tc", longcang: "pen-tc" },
                ja: { song: "song-ja", hei: "hei-ja", kai: "kai-ja", brush: "brush-ja", xing: "xing-ja", xiaowei: "xiaowei-ja", longcang: "pen-ja" } };
  const css = (base, lang) => FAMILY.map(f => `@font-face{font-family:"kp-${f}";src:url(${base}${(OWN[lang] || {})[f] || f}.woff2) format("woff2");font-weight:100 900;font-stretch:62% 125%;font-display:swap}`).join("") + `
.kc{position:relative;overflow:hidden;width:1080px;color:#17181a;text-align:left;line-height:1.2;letter-spacing:0;font-weight:400;-webkit-text-size-adjust:none}
.kc *{box-sizing:border-box}.kc div,.kc img,.kc svg,.kc canvas{position:absolute;max-width:none;margin:0;padding:0;border-radius:0}
.kc img{object-fit:cover}
.kc .song{font-family:"kp-song",serif}.kc .hei{font-family:"kp-hei",sans-serif}.kc .brush{font-family:"kp-brush","kp-song",cursive}
.kc .xing{font-family:"kp-xing","kp-kai",cursive}.kc .xiaowei{font-family:"kp-xiaowei","kp-song",serif}.kc .kai{font-family:"kp-kai","kp-song",serif}
.kc .bodoni{font-family:"kp-bodoni","kp-song",serif}.kc .bodi{font-family:"kp-bodoni-i","kp-song",serif}
.kc .corm{font-family:"kp-corm","kp-song",serif}.kc .cormi{font-family:"kp-corm-i","kp-kai",serif}
.kc .arch{font-family:"kp-arch","kp-hei",sans-serif}.kc .anton{font-family:"kp-anton","kp-hei",sans-serif}
.kc .mono{font-family:"kp-mono","kp-hei",monospace}.kc .pen{font-family:"kp-pen","kp-longcang",cursive}`;

  // ---------------------------------------------------------------- small helpers
  const esc = s => String(s == null ? "" : s).replace(/[&<>"]/g, c => ({ "&":"&amp;", "<":"&lt;", ">":"&gt;", '"':"&quot;" }[c]));
  const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
  const rng = s => () => { s = (s + 0x6D2B79F5) | 0; let t = Math.imul(s ^ (s >>> 15), 1 | s); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
  const hsl = (c, l, s, a) => `hsla(${Math.round(c.h)},${Math.round(clamp(s === undefined ? c.s : s, 0, 100))}%,${Math.round(l === undefined ? c.l : l)}%,${a === undefined ? 1 : a})`;
  function hex(c) { const s = c.s / 100, l = c.l / 100, k = n => (n + c.h / 30) % 12, a = s * Math.min(l, 1 - l), f = n => Math.round(255 * (l - a * Math.max(-1, Math.min(k(n) - 3, 9 - k(n), 1)))).toString(16).padStart(2, "0"); return ("#" + f(0) + f(8) + f(4)).toUpperCase(); }
  // where: {l, t, r, b, w, h} in px
  const at = o => ["l:left", "t:top", "r:right", "b:bottom", "w:width", "h:height"].map(p => { const [k, n] = p.split(":"); return o[k] === undefined ? "" : `${n}:${+o[k].toFixed(2)}px;`; }).join("");
  const box = (o, style, inner) => `<div style="${at(o)}${style || ""}">${inner || ""}</div>`;
  // a line that wraps does so after a comma or a stop when it can, not inside a word
  const clauses = s => String(s).split(/(?<=[，。；：、！？,;:.!?])(?=[^，。；：、！？,;:.!?])/).map(x => { const t = x.replace(/^ +/, ""); return (t.length < x.length ? " " : "") + `<span style="display:inline-block">${esc(t)}</span>`; }).join("");
  // words: f font class, s size, c colour, fw/fh: made smaller until they fit; w: they wrap in that width
  const tx = (o, s) => s === "" || s == null ? "" : `<div class="${o.f || "hei"}" style="${at(o)}font-size:${o.s}px;white-space:${o.w ? "pre-wrap;text-wrap:balance" : "nowrap"};${o.c ? `color:${o.c};` : ""}${o.lh ? `line-height:${o.lh};` : ""}${o.ls ? `letter-spacing:${o.ls}em;` : ""}${o.fwt ? `font-weight:${o.fwt};` : ""}${o.al ? `text-align:${o.al};` : ""}${o.css || ""}"${o.fw ? ` data-fw="${o.fw}"` : ""}${o.fh ? ` data-fh="${o.fh}"` : ""}>${o.raw ? s : o.w && !String(s).includes("\n") ? clauses(s) : esc(s)}</div>`;
  const svg = (o, inner, style, vb) => `<svg style="${at(o)}${style || ""}" viewBox="${vb || `0 0 ${o.w} ${o.h}`}" fill="none">${inner}</svg>`;
  // the photo's place: whole, the page growing with it (min..max high), then the photo getting narrower
  function room(d, o) {
    const min = o.min === undefined ? 1080 : o.min, max = o.max || 1440, left = o.left === undefined ? o.side : o.left, right = o.right === undefined ? o.side : o.right;
    let top = o.top, w = 1080 - left - right, h = w / d.ratio, H = top + h + o.foot;
    if (H > max) { h = max - top - o.foot; w = h * d.ratio; H = max; }
    if (H < min) { top += (min - H) * (o.lift === undefined ? .4 : o.lift); H = min; }
    H = Math.round(H);
    return { x: left + (1080 - left - right - w) / 2, y: top, w, h, H, F: top + h };
  }
  const ph = (r, d, style) => `<img class="ph" src="${d.src}" alt="" draggable="false" style="${at({ l: r.x, t: r.y, w: r.w, h: r.h })}object-fit:fill;${style || ""}">`;
  const page = (H, bg, ...parts) => ({ H, bg, body: parts.join("") });
  const uri = (w, h, inner) => `url("data:image/svg+xml,${encodeURIComponent(`<svg xmlns='http://www.w3.org/2000/svg' width='${w}' height='${h}' fill='none'>${inner}</svg>`)}")`;
  // paper's grain: specks, some lighter, some darker
  const grain = (() => { const memo = {}; return (a, dark) => memo[a + dark] || (memo[a + dark] = (() => { const r = rng(9); let s = ""; for (let i = 0; i < 420; i++) s += `<rect x='${(r() * 240).toFixed(1)}' y='${(r() * 240).toFixed(1)}' width='${(1 + r() * 1.6).toFixed(1)}' height='1.2' fill='${r() < .5 ? "white" : dark || "black"}' opacity='${(a * (.4 + r())).toFixed(3)}'/>`; return uri(240, 240, s); })()); })();
  const seal = (l, t, w, s, c) => { const k = [...s].slice(0, 4), n = k.length, two = n > 1; return box({ l, t, w, h: w }, `background:${c || "#b5261e"};border-radius:${w * .1}px;transform:rotate(-1.5deg);display:flex;flex-wrap:wrap;flex-direction:column;align-content:center;justify-content:center;writing-mode:horizontal-tb`,
    `<span class="xiaowei" style="font-size:${n === 1 ? w * .66 : two && n > 2 ? w * .4 : w * .42}px;line-height:1.05;color:#fff6e8;text-align:center">${esc(n > 2 ? k[0] + k[1] : k[0])}${n > 1 ? "<br>" + esc(n > 2 ? k.slice(2).join("") : k[1]) : ""}</span>`); };
  const tape = (l, t, w, rot, c) => box({ l, t, w, h: 50 }, `transform:rotate(${rot}deg);background:${c || "rgba(255,250,225,.62)"};box-shadow:0 1px 4px rgba(0,0,0,.14);clip-path:polygon(0 0,2% 14%,0 28%,2% 42%,0 56%,2% 70%,0 84%,2% 100%,98% 100%,100% 84%,98% 70%,100% 56%,98% 42%,100% 28%,98% 14%,100% 0)`);
  const rows = (o, list) => tx({ ...o, raw: 1 }, list.filter(Boolean).map(esc).join("<br>"));

  // ---------------------------------------------------------------- the scenes' names (wishes.cpp): title, English title, one character
  const SCENES = { peaks: ["山", "Peaks", "山", "mount"], snowpeak: ["雪山", "Snow Peaks", "雪", "mount"], valley: ["山谷", "The Valley", "谷", "mount"], sea: ["海", "The Sea", "海", "water"], coast: ["海岸", "The Coast", "岸", "water"], beach: ["沙滩", "The Beach", "浪", "water"],
    island: ["海岛", "The Island", "岛", "water"], sunset: ["日落", "Sundown", "暮", "sky"], citynight: ["夜", "City Lights", "夜", "night"], stars: ["星空", "Stars", "星", "night"], lake: ["湖", "The Lake", "湖", "water"], river: ["河", "The River", "河", "water"],
    waterfall: ["瀑布", "The Falls", "瀑", "water"], forest: ["树", "The Trees", "树", "wood"], autumn: ["秋", "Autumn", "秋", "wood"], flowers: ["花海", "In Bloom", "花", "flower"], blossom: ["花期", "Blossom", "樱", "flower"], flower: ["一朵花", "A Flower", "花", "flower"],
    snow: ["雪", "Snow", "雪", "snow"], desert: ["沙丘", "The Dunes", "沙", "mount"], canyon: ["峡谷", "The Canyon", "谷", "mount"], grass: ["旷野", "Open Country", "野", "wood"], sky: ["云", "Clouds", "云", "sky"], rainbow: ["虹", "Rainbow", "虹", "sky"], fog: ["雾", "Mist", "雾", "sky"],
    road: ["路上", "On the Road", "路", "road"], oldtown: ["老街", "Old Town", "巷", "old"], harbour: ["泊", "The Harbour", "舟", "old"], castle: ["古堡", "Old Stones", "堡", "old"], temple: ["檐下", "Under the Eaves", "寺", "asia"], skyline: ["城", "The City", "城", "city"], bridge: ["桥", "The Bridge", "桥", "city"],
    food: ["一桌好菜", "At the Table", "味", "food"], sweet: ["一杯", "A Cup of Something", "茶", "food"], fruit: ["时令", "In Season", "果", "food"], books: ["书", "Pages", "书", "room"], concert: ["现场", "Live", "乐", "fest"], cat: ["猫", "The Cat", "猫", "pet"], dog: ["狗", "Good Dog", "犬", "pet"], bird: ["鸟", "Wings", "鸟", "wild"],
    animal: ["它", "Wild", "野", "wild"], alone: ["一个人", "Alone, Content", "人", "one"], two: ["两个人", "The Two of Us", "伴", "one"], together: ["在一起", "Together", "聚", "many"], child: ["小时候", "Small Days", "童", "many"], portrait: ["那时", "Portrait", "颜", "one"], fireworks: ["烟花", "Fireworks", "焰", "fest"],
    festive: ["灯火", "Lights", "灯", "fest"], camp: ["野营", "Under Canvas", "营", "road"], plane: ["云上", "Above the Clouds", "翔", "sky"], underwater: ["深处", "The Deep", "鱼", "wild"], room: ["在家", "At Home", "家", "room"], garden: ["园子", "The Garden", "园", "flower"] };
  const MON = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"];

  function data(i, pal) {
    // zh: any of the three languages that are not English; their texts through lang.js
    const zh = i.lang !== "en", t = (a, b) => KL.t(i.lang, a, b), top = (i.scenes || []).find(s => SCENES[s.scene]), sc = top ? SCENES[top.scene] : ["日子", "A Day", "日", "other"];
    const cut = (s, sep) => (s || "").split(sep).map(x => x.trim()).filter(Boolean), pz = cut(i.place, " · "), pe = cut(i.place_en, ", "), has = !!(i.show_place && (pz.length || pe.length));
    const [y, m, dd] = (i.date || "").split("-").map(Number), D = !!y;
    const d = { zh, t, lang: i.lang, src: i.src, thumb: i.thumb || i.src, ratio: i.w / i.h, seed: (i.id % 99991) + 3, line: i.line || "", scenes: i.scenes || [], sure: !!top, glyph: i.lang === "en" ? sc[2] : t(sc[2], ""), scene: t(sc[0], sc[1]), sceneEn: sc[1], people: !!i.people,
      hasPlace: has, town: has ? (zh ? pz[0] : pe[0]) || "" : "", townEn: has ? pe[0] || "" : "", land: has ? (zh ? pz[pz.length - 1] : pe[pe.length - 1]) || "" : "", landEn: has ? pe[pe.length - 1] || "" : "",
      hasDate: D && i.show_place, y, m, dd, time: i.time || "", hour: +(i.time || "12").slice(0, 2), camera: i.camera || "", lens: i.lens || "", brand: "KairoPhoto" };
    d.title = d.town || d.scene; d.titleEn = d.townEn || d.sceneEn; d.where = [d.town, d.land !== d.town ? d.land : ""].filter(Boolean).join(zh ? " · " : ", ");
    const p2 = n => String(n).padStart(2, "0");
    d.ymd = d.hasDate ? `${y}.${p2(m)}.${p2(dd)}` : ""; d.ym = d.hasDate ? `${y}.${p2(m)}` : ""; d.md = d.hasDate ? `${p2(m)}.${p2(dd)}` : ""; d.dateLong = d.hasDate ? (zh ? `${y}年${m}月${dd}日` : `${MON[m - 1]} ${dd}, ${y}`) : ""; d.mon = d.hasDate ? MON[m - 1] : "";
    d.days = d.hasDate ? Math.round((Date.UTC(...(i.today || new Date().toISOString().slice(0, 10)).split("-").map((v, k) => k === 1 ? v - 1 : +v)) - Date.UTC(y, m - 1, dd)) / 864e5) : 0;
    // rounded to a tenth of a degree (about 10 km): the region, not the spot
    const dm = (v, a, b) => { const q = Math.round(Math.abs(v) * 10) / 10; return `${Math.floor(q)}°${p2(Math.round((q % 1) * 60))}′${v >= 0 ? a : b}`; };
    d.coord = has && i.lat !== undefined ? [dm(i.lat, "N", "S"), dm(i.lon, "E", "W")] : null;
    d.pal = pal; d.main = [...pal].sort((a, b) => b.s * Math.sqrt(b.n) - a.s * Math.sqrt(a.n))[0]; d.tone = i.tone === undefined ? pal.reduce((s, c) => s + c.l * c.n, 0) / pal.reduce((s, c) => s + c.n, 0) : i.tone;
    d.meta = [d.where, d.ym].filter(Boolean).join(" · ");
    return d;
  }

  // ---------------------------------------------------------------- the templates
  // fit: what suits it: kinds of scene (SCENES' last word) from 0 to 1, o: "l"/"p" (a wide or a tall photo), dark/light, need
  const T = [];
  const add = (id, cat, zh, en, fit, draw) => T.push({ id, cat, zh, en, fit, draw });
  const cats = [["travel", "旅行", "Travel"], ["film", "电影", "Cinema"], ["mag", "杂志", "Magazine"], ["gallery", "画廊", "Gallery"], ["analog", "胶片", "Film"], ["east", "东方", "Eastern"], ["colour", "取色", "Colour"], ["type", "字体", "Type"], ["note", "手账", "Journal"], ["fest", "节日", "Occasions"]];

  // ---- travel
  add("postcard", "travel", "明信片", "Postcard", { water: .9, old: 1, city: .7, mount: .6, asia: .6, need: ["place"] }, d => {
    const r = room(d, { top: 62, side: 62, foot: 352 }), y = r.F, S = 150;
    const mark = d.hasDate ? svg({ l: 716, t: y + 44, w: 190, h: 190 }, `<circle cx="95" cy="95" r="84" stroke="#3a4a63" stroke-width="3.5"/><circle cx="95" cy="95" r="58" stroke="#3a4a63" stroke-width="2"/><path d="M186 62q26 10 52 0t52 0M186 86q26 10 52 0t52 0M186 110q26 10 52 0t52 0" stroke="#3a4a63" stroke-width="3"/><path id="pm${d.seed}" d="M24 95a71 71 0 0 1 142 0"/><text font-family="kp-arch" font-size="17" font-weight="600" letter-spacing="2" fill="#3a4a63" text-anchor="middle"><textPath href="#pm${d.seed}" startOffset="50%">${esc((d.townEn || "KAIROPHOTO").toUpperCase().slice(0, 16))}</textPath></text><text x="95" y="93" font-family="kp-arch" font-size="26" font-weight="700" fill="#3a4a63" text-anchor="middle">${esc(d.md)}</text><text x="95" y="117" font-family="kp-arch" font-size="19" font-weight="600" fill="#3a4a63" text-anchor="middle">${d.y}</text>`, "overflow:visible;opacity:.82;transform:rotate(-9deg)") : "";
    return page(r.H, `repeating-linear-gradient(-45deg,#c0303a 0 30px,#fbf6ea 30px 60px,#2b558f 60px 90px,#fbf6ea 90px 120px)`,
      box({ l: 26, t: 26, w: 1028, h: r.H - 52 }, `background:#fbf6ea ${grain(.05)}`), ph(r, d),
      tx({ f: "cormi", l: 66, t: y + 40, s: 44, c: "#8b3a34" }, d.zh ? "Greetings from" : "Greetings from"),
      tx({ f: "xiaowei", l: 62, t: y + 90, s: 96, c: "#22304a", fw: 560, lh: 1.1 }, d.title), tx({ f: "kai", l: 66, t: y + 214, s: 31, c: "#22304a", w: 560, fh: 92, lh: 1.45 }, d.line),
      box({ l: 1014 - S, t: y + 38, w: S, h: S * 1.22 }, `background:#fff;box-shadow:0 1px 5px rgba(0,0,0,.22);-webkit-mask:radial-gradient(circle 6px at 0 0,#0000 98%,#000) -9.4px -9.1px/18.75px 18.3px;mask:radial-gradient(circle 5.5px at 50% 50%,#0000 98%,#000) -9.4px -9.1px/18.75px 18.3px`),
      box({ l: 1014 - S + 8, t: y + 46, w: S - 16, h: S * 1.22 - 16 }, "background:#fff"), `<img src="${d.thumb}" alt="" style="${at({ l: 1014 - S + 14, t: y + 52, w: S - 28, h: S * 1.22 - 28 })}">`, mark,
      tx({ f: "arch", r: 66, t: y + 262, s: 19, c: "#6b7180", al: "right", lh: 1.7, raw: 1 }, [d.where, d.brand].filter(Boolean).map(esc).join("<br>")));
  });
  add("boarding", "travel", "登机牌", "Boarding Pass", { sky: .9, city: .8, water: .6, road: .5, old: .6, need: ["place", "date"] }, d => {
    const m = 40, r = room(d, { top: m, side: m, foot: 420 }), y = r.F, w = 1080 - 2 * m, bg = hsl(d.main, 30, clamp(d.main.s, 10, 45)), ink = "#1b2230", rnd = rng(d.seed);
    let bars = ""; for (let x = 0; x < 250;) { const b = 2 + Math.floor(rnd() * 4) * 1.8; bars += `<rect x="${x.toFixed(1)}" width="${b}" height="92" fill="${ink}"/>`; x += b + 2 + rnd() * 6; }
    const cell = (x, t, k, v, s) => tx({ f: "arch", l: x, t, s: 16, c: "#8a90a0", ls: .1, fwt: 500 }, k) + tx({ f: "arch", l: x, t: t + 24, s: s || 34, c: ink, fwt: 650, fw: 300 }, v);
    const notch = (x) => box({ l: x - 22, t: y + 196, w: 44, h: 44 }, `border-radius:50%;background:${bg}`);
    return page(r.H, bg, box({ l: m, t: m, w, h: r.H - 2 * m }, "background:#fff;border-radius:26px;box-shadow:0 14px 40px rgba(0,0,0,.25)"),
      ph(r, d, r.w > w - 4 ? "border-radius:26px 26px 0 0" : "margin-top:26px;transform:translateY(-13px)"),
      tx({ f: "arch", l: 82, t: y + 24, s: 112, c: ink, fwt: 800, lh: 1.12, fw: 912, css: "letter-spacing:-.03em" }, d.title), tx({ f: "arch", r: 84, t: y + 158, s: 23, c: "#6d7382", fw: 420 }, d.land),
      tx({ f: "arch", l: 86, t: y + 160, s: 20, c: hsl(d.main, 38, 55), ls: .22, fwt: 600 }, d.zh ? "BOARDING PASS · " + d.t("登机牌", "") : "BOARDING PASS"),
      box({ l: m + 34, t: y + 217, w: w - 68, h: 0 }, "border-top:3px dashed #cfd3dc"), notch(m), notch(m + w),
      cell(84, y + 244, "DATE", d.ymd), cell(320, y + 244, "TIME", d.time || "—"), d.coord ? cell(480, y + 244, "LATITUDE", d.coord[0]) : "",
      tx({ f: "kai", l: 84, t: y + 322, s: 26, c: ink, w: 590, fh: 44 }, d.line), svg({ l: 744, t: y + 246, w: 252, h: 92 }, bars), tx({ f: "mono", r: 84, t: y + 344, s: 15, c: "#8a90a0", ls: .12 }, `KAIROPHOTO ${d.ymd.replace(/\./g, "")}`));
  });
  add("coords", "travel", "坐标", "Coordinates", { mount: 1, wood: .7, road: .8, water: .6, snow: .6, dark: .2, need: ["coord"] }, d => {
    const r = room(d, { top: 74, side: 74, foot: 356 }), y = r.F, g = d.main, bg = hsl(g, 14, clamp(g.s, 14, 40)), rnd = rng(d.seed); let c = "";
    for (const [cx, cy, n] of [[200, r.H - 120, 11], [930, 160, 10], [820, r.H - 40, 8]]) { const a = [rnd() * 6, rnd() * 6, rnd() * 6]; for (let k = 1; k <= n; k++) { let p = ""; for (let t = 0; t <= 60; t++) { const q = t / 60 * 6.2832, R = k * 44 * (1 + .16 * Math.sin(2 * q + a[0]) + .1 * Math.sin(3 * q + a[1]) + .05 * Math.sin(5 * q + a[2])); p += (t ? "L" : "M") + (cx + Math.cos(q) * R * 1.25).toFixed(0) + " " + (cy + Math.sin(q) * R).toFixed(0); } c += `<path d="${p}Z" stroke="${hsl(g, 72, 30, k % 4 ? .13 : .26)}" stroke-width="2"/>`; } }
    const k = 26, X = [r.x - 16, r.x + r.w + 16], Y = [r.y - 16, r.F + 16], cr = X.map((x, i) => Y.map((v, j) => `<path d="M${x} ${v + (j ? -k : k)}V${v}H${x + (i ? -k : k)}" stroke="#f3efe2" stroke-width="3"/>`).join("")).join("");
    return page(r.H, bg, svg({ l: 0, t: 0, w: 1080, h: r.H }, c), ph(r, d), svg({ l: 0, t: 0, w: 1080, h: r.H }, cr),
      tx({ f: "mono", l: 74, t: y + 62, s: 62, c: "#f7f2e4", fwt: 500, lh: 1.24, raw: 1 }, d.coord.map(esc).join("<br>")),
      tx({ f: "xiaowei", r: 74, t: y + 60, s: 60, c: "#f7f2e4", fw: 420 }, d.title), tx({ f: "mono", r: 74, t: y + 146, s: 22, c: hsl(g, 74, 28) }, [d.land, d.ymd].filter(Boolean).join("  ")),
      box({ l: 74, t: y + 238, w: 932, h: 2 }, `background:${hsl(g, 60, 24, .5)}`), tx({ f: "kai", l: 74, t: y + 260, s: 29, c: "#efe8d6", w: 740, fh: 46 }, d.line), tx({ f: "mono", r: 74, t: y + 268, s: 17, c: hsl(g, 62, 20) }, d.brand));
  });

  // ---- cinema
  add("scope", "film", "宽银幕", "Widescreen", { night: 1, sky: .8, road: .9, one: .5, city: .7, water: .4, snow: .4, o: "l", dark: .2, base: -.12 }, d => {
    const r = room(d, { top: 128, side: 0, foot: 262 }), when = d.hour < 6 ? ["夜", "NIGHT"] : d.hour < 9 ? ["清晨", "MORNING"] : d.hour < 17 ? ["日", "DAY"] : d.hour < 20 ? ["黄昏", "DUSK"] : ["夜", "NIGHT"];
    return page(r.H, "#000", tx({ f: "mono", l: 48, t: 52, s: 20, c: "#8d8d88", ls: .06, fw: 700 }, d.zh ? `${d.t("外景", "")} ${d.title}${d.time ? " — " + d.t(when[0], "") : ""}` : `EXT. ${d.title.toUpperCase()}${d.time ? " — " + when[1] : ""}`), tx({ f: "mono", r: 48, t: 52, s: 20, c: "#8d8d88", ls: .06 }, d.ymd), ph(r, d),
      tx({ f: "hei", l: 90, t: r.F + 66, w: 900, s: 41, c: "#f5edd4", al: "center", fh: 116, lh: 1.42, css: "text-wrap:balance" }, d.line), tx({ f: "mono", l: 0, w: 1080, b: 30, s: 16, c: "#55554f", al: "center" }, d.brand));
  });
  add("onesheet", "film", "电影海报", "One-Sheet", { one: 1, many: .6, night: .8, city: .8, wild: .7, fest: .7, snow: .5, o: "p", dark: .4 }, d => {
    const r = room(d, { top: 60, side: 60, foot: 404 }), y = r.F, bg = hsl(d.main, 9, clamp(d.main.s * .6, 6, 34)), c = "#f1eadb", hot = hsl(d.main, 64, clamp(d.main.s, 40, 85));
    const bill = [d.where && ["IN", d.where], d.dateLong && ["ON", d.dateLong], d.camera && ["SHOT ON", d.camera], ["PRESENTED BY", d.brand]].filter(Boolean).map(([k, v]) => `<span style="font-size:.62em;opacity:.72">${k}</span> ${esc(v.toUpperCase())}`).join(" &nbsp; ");
    return page(r.H, bg, ph(r, d), tx({ f: "cormi", l: 60, w: 960, t: y + 34, s: 34, c, al: "center", fh: 50, fwt: 500 }, d.line),
      tx({ f: d.zh ? "song" : "anton", l: 540, t: y + 92, s: d.zh ? 150 : 176, c: hot, lh: 1.12, fw: 960, fwt: d.zh ? 900 : 400, css: "transform:translateX(-50%);" + (d.zh ? "letter-spacing:.08em;margin-left:.04em" : "text-transform:uppercase") }, d.title),
      tx({ f: "arch", l: 60, w: 960, t: y + 306, s: 25, c, al: "center", raw: 1, fh: 74, lh: 1.42, css: "font-stretch:62%;letter-spacing:.05em;text-wrap:balance" }, bill));
  });
  add("slate", "film", "场记板", "Slate", { many: .7, pet: .7, fest: .8, road: .6, one: .5, city: .5, need: ["date"] }, d => {
    const r = room(d, { top: 136, side: 56, foot: 372 }), y = r.F + 40, c = "#f4f3ee", L = 56, W = 968, ln = "background:#f4f3ee;opacity:.75";
    const cell = (x, t, k, v, w, s) => tx({ f: "arch", l: x + 18, t: t + 12, s: 17, c, ls: .1, css: "opacity:.75" }, k) + tx({ f: "pen", l: x + 18, t: t + 30, s: s || 60, c, fwt: 600, fw: w - 34, lh: 1.2 }, v);
    return page(r.H, `#1a1b1d ${grain(.06)}`, box({ l: 0, t: 0, w: 1080, h: 82 }, "background:repeating-linear-gradient(-58deg,#f4f3ee 0 92px,#121314 92px 184px)"), box({ l: 0, t: 82, w: 1080, h: 6 }, "background:#000"), ph(r, d),
      box({ l: L, t: y, w: W, h: 226 }, "border:3px solid rgba(244,243,238,.75)"), box({ l: L, t: y + 112, w: W, h: 3 }, ln), box({ l: 640, t: y, w: 3, h: 226 }, ln), box({ l: 830, t: y + 112, w: 3, h: 114 }, ln),
      cell(L, y, "PRODUCTION", d.title, 584), cell(640, y, "DATE", d.ymd, 384), cell(L, y + 112, "SCENE", d.scene === d.title ? d.land || d.sceneEn : d.scene, 584), cell(640, y + 112, "TAKE", "1", 190), cell(830, y + 112, "TIME", d.time || "—", 194),
      tx({ f: "kai", l: L, t: y + 250, s: 30, c, w: 760, fh: 46 }, d.line), tx({ f: "mono", r: 56, t: y + 260, s: 17, c: "#8c8c88" }, d.brand));
  });

  // ---- magazine
  add("cover", "mag", "封面", "Cover", { one: 1, city: .9, flower: .7, food: .7, many: .5, old: .6, room: .6, o: "p", light: .2 }, d => {
    const r = room(d, { top: 252, side: 56, foot: 244 }), y = r.F, hot = hsl(d.main, 36, clamp(d.main.s, 30, 80));
    return page(r.H, "#fdfdfb", tx({ f: d.zh && !/^[ -~]+$/.test(d.title) ? "song" : "bodoni", l: 540, t: 34, s: 176, fwt: d.zh ? 800 : 600, lh: 1.02, fw: 968, css: "transform:translateX(-50%);letter-spacing:-.02em" }, d.title),
      box({ l: 56, t: 226, w: 968, h: 2 }, "background:#17181a"), ph(r, d), tx({ f: "arch", l: 58, t: y + 26, s: 19, fwt: 600, ls: .06 }, d.hasDate ? `No. ${String(d.m).padStart(2, "0")} — ${d.zh ? `${d.y} 年 ${d.m} 月` : `${d.mon} ${d.y}`}` : d.brand),
      tx({ f: "arch", r: 58, t: y + 26, s: 19, fwt: 600, ls: .06, c: hot }, d.land || d.sceneEn), tx({ f: d.zh ? "song" : "corm", l: 56, t: y + 72, s: 47, fwt: 600, w: 780, fh: 134, lh: 1.32, css: "text-wrap:balance" }, d.line), tx({ f: "arch", r: 58, b: 44, s: 17, c: "#8a8a86" }, d.hasDate ? d.brand : ""));
  });
  add("feature", "mag", "内页", "Feature", { mount: .6, old: .9, wood: .7, flower: .7, food: .8, wild: .8, room: .7, asia: .5, light: .2 }, d => {
    const r = room(d, { top: 0, side: 0, foot: 430, max: 1440 }), y = r.F, g = hsl(d.main, 34, clamp(d.main.s, 25, 70));
    return page(r.H, "#fbfaf6", ph(r, d), box({ l: 64, t: y + 56, w: 70, h: 8 }, `background:${g}`), tx({ f: "xiaowei", l: 62, t: y + 82, s: 88, fw: 560, lh: 1.15 }, d.title), d.zh && d.titleEn !== d.title ? tx({ f: "cormi", l: 64, t: y + 192, s: 40, c: "#77756e", fw: 540 }, d.titleEn) : "",
      tx({ f: "song", l: 64, t: y + (d.zh && d.titleEn !== d.title ? 266 : 216), s: 32, w: 560, fh: 104, lh: 1.62 }, d.line), box({ l: 700, t: y + 60, w: 1, h: 290 }, "background:#cfccc2"),
      rows({ f: "arch", l: 736, t: y + 54, s: 20, c: "#55534d", lh: 1.95 }, [d.where, d.dateLong, d.time, d.camera, d.lens && d.lens.length < 34 ? "" : ""]), tx({ f: "corm", r: 64, b: 40, s: 34, fwt: 600 }, d.hasDate ? String(d.dd) : "1"), tx({ f: "arch", l: 736, b: 46, s: 17, c: "#99968c" }, d.brand));
  });
  add("journal", "mag", "季刊", "Quarterly", { city: 1, old: .7, room: .8, water: .5, one: .6, food: .6, sky: .5 }, d => {
    const S = 150, r = room(d, { top: 56, left: S + 56, right: 56, side: 56, foot: 270, lift: .3 }), y = r.F, g = hsl(d.main, clamp(d.main.l, 26, 44), clamp(d.main.s, 24, 74));
    return page(r.H, "#f7f5f0", box({ l: 0, t: 0, w: S, h: r.H }, `background:${g}`), tx({ f: "arch", l: S / 2, t: r.H / 2, s: 62, c: "#fff", fwt: 750, fw: r.H - 330, css: "transform:translate(-50%,-50%) rotate(-90deg);font-stretch:110%;letter-spacing:.01em" }, d.titleEn),
      tx({ f: "arch", l: 0, w: S, t: 50, s: 50, c: "#fff", al: "center", fwt: 750 }, d.hasDate ? String(d.m).padStart(2, "0") : "01"), tx({ f: "arch", l: 0, w: S, b: 50, s: 24, c: "#fff", al: "center", fwt: 500 }, d.hasDate ? String(d.y) : ""), ph(r, d),
      tx({ f: "song", l: S + 56, t: y + 48, s: 38, fwt: 600, w: 640, fh: 116, lh: 1.5 }, d.line), rows({ f: "arch", l: S + 58, b: 44, s: 19, c: "#77746b", lh: 1.7 }, [[d.where, d.ymd].filter(Boolean).join("   ")]), tx({ f: "arch", r: 56, b: 47, s: 17, c: "#99968c" }, d.brand));
  });

  // ---- gallery
  add("museum", "gallery", "展签", "On the Wall", { mount: .8, sky: .8, snow: .8, water: .8, wood: .8, fog: 1, one: .6, wild: .8, flower: .6, light: .2 }, d => {
    const p = 72, r = room(d, { top: 84 + p, side: 96 + p, foot: 318 + p }), f = { l: r.x - p, t: r.y - p, w: r.w + 2 * p, h: r.h + 2 * p }, y = f.t + f.h;
    return page(r.H, "linear-gradient(180deg,#efedea,#dfdcd7)", box({ l: 0, t: 0, w: 1080, h: r.H }, "background:radial-gradient(ellipse 80% 60% at 50% 12%,rgba(255,255,255,.75),rgba(255,255,255,0))"),
      box({ l: f.l - 16, t: f.t - 16, w: f.w + 32, h: f.h + 32 }, "background:linear-gradient(135deg,#3a342e,#1c1815 60%);box-shadow:0 4px 8px rgba(0,0,0,.25),0 34px 60px rgba(0,0,0,.32)"), box(f, "background:#fdfcfa;box-shadow:inset 0 3px 12px rgba(0,0,0,.28)"), ph(r, d, "box-shadow:0 0 0 1px rgba(0,0,0,.18)"),
      box({ l: 540 - 260, t: y + 88, w: 520, h: 176 }, "background:#fff;box-shadow:0 2px 6px rgba(0,0,0,.2),0 8px 18px rgba(0,0,0,.08)"), tx({ f: "song", l: 304, t: y + 106, s: 30, fwt: 700, fw: 470 }, d.title + (d.hasDate ? `${d.zh ? "，" : ", "}${d.y}` : "")),
      tx({ f: "song", l: 304, t: y + 156, s: 22, c: "#3f3d39", w: 472, fh: 66, lh: 1.5 }, d.line), tx({ f: "arch", l: 304, t: y + 230, s: 15, c: "#8c8983" }, [d.t("摄影", "Photograph"), d.camera, d.brand].filter(Boolean).join(" · ")));
  });
  add("mat", "gallery", "双层卡纸", "Double Mat", { flower: .9, one: .8, many: .9, old: .7, asia: .6, wood: .6, pet: .6, water: .5 }, d => {
    const r = room(d, { top: 112, side: 112, foot: 306 }), y = r.F, g = d.main, dk = d.tone < 62, bg = hsl(g, dk ? 24 : 33, clamp(g.s * .55, 6, 32)), ink = hsl(g, 88, 26), b = 26;
    return page(r.H, `${bg}`, box({ l: 0, t: 0, w: 1080, h: r.H }, `background:${grain(.09)};box-shadow:inset 0 0 90px rgba(0,0,0,.28)`), box({ l: r.x - b - 5, t: r.y - b - 5, w: r.w + 2 * b + 10, h: r.h + 2 * b + 10 }, "background:linear-gradient(135deg,#c9c4b8,#fffdf6 70%)"),
      box({ l: r.x - b, t: r.y - b, w: r.w + 2 * b, h: r.h + 2 * b }, "background:#f3eee2;box-shadow:inset 3px 4px 9px rgba(0,0,0,.35)"), box({ l: r.x - 4, t: r.y - 4, w: r.w + 8, h: r.h + 8 }, "background:linear-gradient(135deg,#b9b3a5,#fff 70%)"), ph(r, d),
      tx({ f: "xiaowei", l: 540, t: y + 76, s: 54, c: ink, fw: 860, css: "transform:translateX(-50%);letter-spacing:.16em;margin-left:.08em" }, d.title), tx({ f: "kai", l: 170, w: 740, t: y + 156, s: 28, c: ink, al: "center", fh: 80, lh: 1.42, css: "opacity:.9;text-wrap:balance" }, d.line), tx({ f: "corm", l: 0, w: 1080, b: 34, s: 21, c: ink, al: "center", css: "opacity:.62" }, [d.ymd, d.brand].filter(Boolean).join("  ·  ")));
  });
  add("thin", "gallery", "细框", "Hairline", { snow: 1, sky: .9, fog: 1, flower: .8, one: .7, room: .8, water: .6, light: .5 }, d => {
    const r = room(d, { top: 118, side: 118, foot: 300 }), y = r.F;
    return page(r.H, "#fff", box({ l: 40, t: 40, w: 1000, h: r.H - 80 }, "border:1.5px solid #1d1d1f"), ph(r, d), tx({ f: "corm", l: 540, t: y + 58, s: 40, fwt: 600, fw: 800, css: "transform:translateX(-50%);letter-spacing:.3em;margin-left:.15em;text-transform:uppercase" }, d.title),
      tx({ f: "song", l: 180, w: 720, t: y + 124, s: 27, c: "#3b3b3d", al: "center", fh: 80, lh: 1.5, css: "text-wrap:balance" }, d.line), tx({ f: "corm", l: 0, w: 1080, b: 62, s: 20, c: "#8e8e90", al: "center", ls: .06 }, [d.ymd, d.brand].filter(Boolean).join("  ·  ")));
  });

  // ---- film
  add("instant", "analog", "拍立得", "Instant", { pet: .9, many: 1, one: .8, food: .8, water: .5, room: .6 }, d => {
    const m = 46, r = room(d, { top: 78 + m, side: 92 + m, foot: 356 }), y = r.F, wall = hsl(d.main, 80, clamp(d.main.s * .5, 6, 36)), ink = "#2a3350";
    return page(r.H, `radial-gradient(circle at 30% 15%,${hsl(d.main, 88, clamp(d.main.s * .5, 6, 36))},${wall} 60%,${hsl(d.main, 70, clamp(d.main.s * .5, 6, 34))})`, box({ l: 0, t: 0, w: 1080, h: r.H }, `background:${grain(.05)}`),
      box({ l: r.x - m, t: r.y - m, w: r.w + 2 * m, h: r.H - 78 - r.y + m }, "background:linear-gradient(170deg,#fffefb,#f4f1e9);border-radius:6px;box-shadow:0 2px 4px rgba(0,0,0,.2),0 28px 56px rgba(0,0,0,.28)"), ph(r, d, "box-shadow:0 0 0 1px rgba(0,0,0,.1)"),
      tx({ f: "pen", l: r.x + r.w / 2, t: y + 28, s: 82, c: ink, fwt: 600, fw: r.w - 20, css: "transform:translateX(-50%) rotate(-1.2deg)" }, [d.title, d.hasDate ? `${d.y}.${d.m}` : ""].filter(Boolean).join("  ")), tx({ f: "pen", l: r.x, w: r.w, t: y + 134, s: 42, c: ink, al: "center", fh: 98, lh: 1.16, css: "text-wrap:balance;transform:rotate(-1.2deg)" }, d.line));
  });
  add("negative", "analog", "底片", "Film Strip", { night: 1, city: .9, road: .8, one: .7, fest: .7, old: .6, dark: .5 }, d => {
    const r = room(d, { top: 118, side: 44, foot: 374 }), y = r.F, a = "#f0a23a"; let h = ""; for (let i = 0; i < 12; i++) for (const t of [24, r.H - 62]) h += `<rect x="${24 + i * 90}" y="${t}" width="46" height="38" rx="8" fill="#f6f2ea"/>`;
    return page(r.H, "linear-gradient(180deg,#15100d,#0c0908)", svg({ l: 0, t: 0, w: 1080, h: r.H }, h), tx({ f: "arch", l: 60, t: 76, s: 20, c: a, fwt: 600, ls: .08 }, "KAIRO 400"), tx({ f: "arch", r: 60, t: 76, s: 20, c: a, fwt: 600, ls: .08 }, d.hasDate ? `▸ ${d.dd}A` : "▸ 24A"), ph(r, d, "border-radius:6px"),
      tx({ f: "xiaowei", l: 56, t: y + 40, s: 70, c: "#f6ead6", fw: 600 }, d.title), rows({ f: "mono", r: 56, t: y + 54, s: 21, c: a, al: "right", lh: 1.7 }, [d.ymd, d.camera || d.land]), tx({ f: "kai", l: 58, t: y + 146, s: 32, c: "#e6d9c2", w: 760, fh: 96, lh: 1.42 }, d.line),
      tx({ f: "arch", l: 60, b: 76, s: 19, c: a, fwt: 600, ls: .08 }, d.brand.toUpperCase() + "  SAFETY FILM"), tx({ f: "arch", r: 60, b: 76, s: 19, c: a, fwt: 600, ls: .08 }, d.hasDate ? `${d.dd}` : "24"));
  });
  add("param", "analog", "相机参数条", "Camera Bar", { mount: .7, water: .7, city: .8, wild: .9, night: .7, sky: .6, wood: .6, need: ["camera"] }, d => {
    const r = room(d, { top: 0, side: 0, foot: 206, min: 0, max: 1640 }), y = r.F, make = d.camera.split(" ")[0];
    return page(r.H, "#fff", ph(r, d), tx({ f: "arch", l: 52, t: y + 48, s: 40, fwt: 700, fw: 450 }, d.camera), tx({ f: "kai", l: 52, t: y + 106, s: 26, c: "#6a6b70", w: 540, fh: 70, lh: 1.32 }, d.line), box({ l: 640, t: y + 48, w: 4, h: 108 }, `background:${hsl(d.main, 46, clamp(d.main.s, 30, 80))}`),
      tx({ f: "arch", l: 668, t: y + 44, s: 32, fwt: 650, fw: 360 }, d.where || d.scene), rows({ f: "arch", l: 668, t: y + 92, s: 21, c: "#7c7d82", lh: 1.6 }, [[d.ymd, d.time].filter(Boolean).join("  "), d.brand]) + (make ? "" : ""));
  });

  // ---- eastern
  add("vertical", "east", "竖排诗句", "Vertical Verse", { asia: 1, mount: .9, fog: 1, wood: .9, flower: .8, water: .7, snow: .9, sky: .7, zh: 1 }, d => {
    const bg = `#f4eee0 ${grain(.06, "#7a5a30")}`, ink = "#2b2620";
    if (!d.zh) { const r = room(d, { top: 72, side: 72, foot: 330 }); return page(r.H, bg, ph(r, d), tx({ f: "cormi", l: 72, w: 780, t: r.F + 54, s: 48, c: ink, fh: 132, lh: 1.35 }, d.line), tx({ f: "corm", l: 74, b: 64, s: 24, c: "#7d7262" }, [d.title, d.ymd].filter(Boolean).join("  ·  ")), seal(930, r.F + 60, 78, d.glyph)); }
    // the line in columns, from the right, one for each clause
    const cols = d.line.split(/(?<=[，。；：、！？])/).map(s => s.replace(/[，。；：、！？]/g, "").trim()).filter(Boolean), tall = d.ratio < 1.05, long = Math.max(1, ...cols.map(s => [...s].length));
    const verse = (right, top, h, s) => `<div class="xing" style="right:${right}px;top:${top}px;height:${h}px;writing-mode:vertical-rl;font-size:${Math.min(s, h / (long + .2))}px;line-height:1.5;letter-spacing:.06em;color:${ink};white-space:nowrap">${cols.map(esc).join("<br>")}</div>`;
    const sign = [d.title, d.hasDate ? `${d.y}年${d.m}月` : ""].filter(Boolean).join(" ");
    if (tall) { const C = 96 + cols.length * 84 + 84, r = room(d, { top: 72, left: 64, right: C, side: 64, foot: 72, min: 1000, lift: .5 }); r.x = 64; const x = 1080 - (r.x + r.w), rr = Math.max(48, (x - cols.length * 84 - 60) / 2);
      return page(r.H, bg, ph(r, d), verse(rr, r.y + 10, r.h * .72, 58), `<div class="kai" style="right:${rr + cols.length * 84 + 20}px;top:${r.y + r.h * .3}px;writing-mode:vertical-rl;font-size:25px;color:#7d7262;white-space:nowrap;letter-spacing:.1em">${esc(sign)}</div>`, seal(1080 - rr - 78, r.F - 84, 76, d.glyph), tx({ f: "corm", l: 64, b: 26, s: 19, c: "#a3977f" }, d.brand)); }
    const r = room(d, { top: 64, side: 64, foot: 500 }), y = r.F;
    return page(r.H, bg, ph(r, d), verse(76, y + 52, 392, 52), `<div class="kai" style="right:${76 + cols.length * 80 + 34}px;top:${y + 130}px;writing-mode:vertical-rl;font-size:26px;color:#7d7262;white-space:nowrap;letter-spacing:.12em">${esc(sign)}</div>`,
      `<div class="song" style="left:56px;top:${y + 26}px;font-size:330px;line-height:1.1;color:rgba(80,60,30,.09);font-weight:900">${esc(d.glyph)}</div>`, seal(80, y + 368, 84, d.glyph), tx({ f: "corm", l: 184, b: 56, s: 20, c: "#a3977f" }, d.brand));
  });
  add("scroll", "east", "立轴", "Hanging Scroll", { asia: 1, mount: .8, old: .5, flower: .7, wood: .6, wild: .6, water: .5, snow: .6 }, d => {
    const r = room(d, { top: 116, side: 116, foot: 390 }), y = r.F, g = d.main, p = 40, pat = uri(96, 96, `<path d='M48 6 90 48 48 90 6 48Z M48 26 70 48 48 70 26 48Z M0 0h14M0 0v14M96 0h-14M96 0v14M0 96h14M0 96v-14M96 96h-14M96 96v-14' stroke='#e8c98a' stroke-opacity='.2' stroke-width='2'/>`);
    return page(r.H, `${pat},${hsl(g, 25, clamp(g.s * .6, 12, 38))}`, box({ l: r.x - p, t: r.y - p, w: r.w + 2 * p, h: r.H - 2 * (r.y - p) }, `background:#f6f0e0 ${grain(.05, "#7a5a30")};box-shadow:0 0 0 7px #c9a45c,0 0 0 9px rgba(0,0,0,.25),0 12px 40px rgba(0,0,0,.4)`), ph(r, d, "box-shadow:0 0 0 2px #cdb98e"),
      tx({ f: d.zh ? "brush" : "corm", l: 540, t: y + 44, s: d.zh ? 118 : 86, c: "#2b2620", fw: r.w - 20, fwt: d.zh ? 400 : 600, lh: 1.15, css: "transform:translateX(-50%)" }, d.title), tx({ f: "kai", l: 540 - Math.min(r.w - 140, 700) / 2, w: Math.min(r.w - 140, 700), t: y + 182, s: 30, c: "#4b4234", al: "center", fh: 74, lh: 1.45, css: "text-wrap:balance" }, d.line),
      seal(r.x + r.w - 62, r.H - r.y - 40, 62, d.glyph), tx({ f: "kai", l: r.x, t: r.H - r.y - 10, s: 20, c: "#93866c" }, [d.ymd, d.brand].filter(Boolean).join(" · ")));
  });
  add("lattice", "east", "窗棂", "Lattice", { asia: 1, old: .7, flower: .8, room: .6, food: .7, wood: .5 }, d => {
    const r = room(d, { top: 92, side: 92, foot: 372 }), y = r.F, gd = "#d9b978", bg = "#1d3a35", fy = y + 60, fh = r.H - fy - 60; let s = "";
    const lat = (x, w, flip) => { let q = ""; const X = a => flip ? x + w - a : x + a; for (let i = 0; i < 4; i++) { const k = i * 25; q += `<rect x="${flip ? x : x + k}" y="${k}" width="${w - k}" height="${fh - 2 * k}"/>`; } q += `<path d="M${X(w)} ${fh / 2}H${X(75)}M${X(w * .62)} 75V${fh - 75}"/>`; return q; };
    s = `<g stroke="${gd}" stroke-width="5" opacity=".8">${lat(3, 214)}${lat(863 - 0, 214, 1)}</g>`;
    return page(r.H, `${bg} ${grain(.06)}`, box({ l: 30, t: 30, w: 1020, h: r.H - 60 }, `border:5px solid ${gd}`), box({ l: 42, t: 42, w: 996, h: r.H - 84 }, `border:1.5px solid ${gd}`), box({ l: r.x - 12, t: r.y - 12, w: r.w + 24, h: r.h + 24 }, `border:5px solid ${gd}`), ph(r, d),
      svg({ l: 0, t: fy, w: 1080, h: fh }, s, "clip-path:inset(0 70px)"), box({ l: 268, t: fy - 6, w: 544, h: fh + 12 }, `background:${bg}`), tx({ f: "xiaowei", l: 540, t: fy + 6, s: 82, c: "#f3e3bd", fw: 520, css: "transform:translateX(-50%);letter-spacing:.08em;margin-left:.04em" }, d.title), tx({ f: "kai", l: 280, w: 520, t: fy + 118, s: 29, c: "#e6d7b4", al: "center", fh: 86, lh: 1.45, css: "text-wrap:balance" }, d.line),
      tx({ f: "corm", l: 0, w: 1080, t: fy + fh - 30, s: 21, c: gd, al: "center" }, [d.ymd, d.brand].filter(Boolean).join("  ·  ")));
  });

  // ---- colour
  add("chips", "colour", "色卡", "Swatches", { flower: 1, food: .9, city: .6, sky: .7, wood: .7, water: .6, room: .7, light: .2 }, d => {
    const r = room(d, { top: 52, side: 52, foot: 410 }), y = r.F, p = [...d.pal].sort((a, b) => a.l - b.l).slice(0, 5), n = p.length, gap = 16, w = (976 - gap * (n - 1)) / n;
    return page(r.H, "#fff", ph(r, d), ...p.map((c, i) => box({ l: 52 + i * (w + gap), t: y + 34, w, h: 190 }, "background:#fff;box-shadow:0 0 0 1.5px #e2e2e0", box({ l: 0, t: 0, w, h: 144 }, `background:${hsl(c)}`) + tx({ f: "mono", l: 12, t: 156, s: 18, c: "#4a4b4f" }, hex(c)))),
      tx({ f: "xiaowei", l: 52, t: y + 250, s: 56, fw: 480 }, d.title), tx({ f: "kai", l: 54, t: y + 328, s: 27, c: "#55565a", w: 640, fh: 42 }, d.line), rows({ f: "arch", r: 52, t: y + 264, s: 19, c: "#8a8b8f", al: "right", lh: 1.7 }, [d.land, d.ymd, d.brand]));
  });
  add("stripes", "colour", "色块", "Colour Bands", { sky: 1, water: .8, city: .7, mount: .6, flower: .7, wood: .6, fest: .6 }, d => {
    const r = room(d, { top: 0, side: 0, foot: 420 }), y = r.F, p = [...d.pal].sort((a, b) => a.h + (a.s < 12 ? 400 : 0) - b.h - (b.s < 12 ? 400 : 0)), sum = p.reduce((s, c) => s + Math.sqrt(c.n), 0); let x = 0;
    const bars = p.map((c, i) => { const w = i === p.length - 1 ? 1080 - x : Math.round(1080 * Math.sqrt(c.n) / sum), b = box({ l: x, t: y, w: w + 1, h: 206 }, `background:${hsl(c)}`, tx({ f: "mono", l: 14, b: 12, s: 16, c: c.l > 58 ? "rgba(0,0,0,.6)" : "rgba(255,255,255,.75)" }, w > 110 ? hex(c) : "")); x += w; return b; }).join("");
    return page(r.H, "#f8f6f1", box({ l: 0, t: 0, w: 1080, h: y }, `background:${hsl(d.main, 20, clamp(d.main.s * .5, 5, 30))}`), ph(r, d), bars, tx({ f: "arch", l: 48, t: y + 240, s: 60, fwt: 750, fw: 600, css: "letter-spacing:-.02em" }, d.title), tx({ f: "song", l: 50, t: y + 326, s: 27, c: "#4c4a45", w: 660, fh: 44 }, d.line), rows({ f: "arch", r: 50, t: y + 252, s: 19, c: "#7c7a73", al: "right", lh: 1.75 }, [d.land, d.ymd, d.brand]));
  });
  add("haze", "colour", "渐变", "Haze", { sky: 1, night: .9, water: .8, flower: .8, fest: .8, wild: .6, one: .5 }, d => {
    const r = room(d, { top: 84, side: 84, foot: 330 }), y = r.F, p = [...d.pal].sort((a, b) => b.n - a.n), light = d.tone > 60, L = c => light ? clamp(c.l, 68, 90) : clamp(c.l, 16, 44), g = (c, x, v, z) => `radial-gradient(circle at ${x}% ${v}%,${hsl(c, L(c), clamp(c.s * 1.15, 0, 85), .95)},${hsl(c, L(c), c.s, 0)} ${z}%)`, ink = light ? hsl(d.main, 14, 40) : "#fffaf0";
    return page(r.H, [g(p[1 % p.length], 8, 10, 60), g(p[2 % p.length], 96, 24, 58), g(d.main, 88, 96, 66), g(p[3 % p.length], 6, 92, 60), hsl(p[0], L(p[0]))].join(","), ph(r, d, "border-radius:22px;box-shadow:0 24px 60px rgba(0,0,0,.3)"),
      tx({ f: d.zh ? "xiaowei" : "cormi", l: 540, t: y + 52, s: d.zh ? 82 : 100, c: ink, fw: 900, lh: 1.15, css: "transform:translateX(-50%)" }, d.title), tx({ f: "kai", l: 160, w: 760, t: y + 170, s: 30, c: ink, al: "center", fh: 90, lh: 1.45, css: "text-wrap:balance;opacity:.94" }, d.line), tx({ f: "arch", l: 0, w: 1080, b: 36, s: 18, c: ink, al: "center", css: "opacity:.6" }, [d.meta, d.brand].filter(Boolean).join("  ·  ")));
  });

  // ---- type
  add("swiss", "type", "瑞士", "Swiss", { city: 1, road: .8, room: .7, old: .6, mount: .5, fest: .6 }, d => {
    const r = room(d, { top: 56, side: 56, foot: 420 }), y = r.F, red = "#e2231a", t = d.zh ? d.title : d.title.toLowerCase();
    const col = (x, k, v) => tx({ f: "arch", l: x, t: y + 262, s: 18, c: red, fwt: 650 }, k) + tx({ f: "arch", l: x, t: y + 290, s: 22, w: 290, fh: 86, lh: 1.42 }, v);
    return page(r.H, "#f2f1ed", ph(r, d), tx({ f: "arch", l: 48, t: y + 26, s: 190, fwt: 800, lh: 1.05, fw: 976, css: "letter-spacing:-.055em" }, t), box({ l: 56, t: y + 244, w: 968, h: 4 }, "background:#17181a"),
      tx({ f: "arch", l: 56, t: y + 262, s: 25, fwt: 550, w: 440, fh: 110, lh: 1.45 }, d.line), d.land ? col(560, d.t("地点", "Place"), d.land) : "", d.ymd ? col(740, d.t("日期", "Date"), d.ymd) : "", tx({ f: "arch", r: 56, t: y + 262, s: 18, c: "#8b8a85" }, d.brand));
  });
  add("bigdate", "type", "超大日期", "Big Date", { many: .8, fest: .8, city: .6, food: .7, pet: .6, road: .5, need: ["date"] }, d => {
    const r = room(d, { top: 48, side: 48, foot: 452 }), y = r.F, g = d.main, lt = d.tone > 55, bg = lt ? hsl(g, 93, clamp(g.s * .5, 8, 40)) : hsl(g, 13, clamp(g.s * .7, 8, 42)), hot = lt ? hsl(g, 32, clamp(g.s, 30, 82)) : hsl(g, 68, clamp(g.s, 36, 84)), ink = lt ? hsl(g, 14, 30) : "#f6f1e6";
    return page(r.H, bg, ph(r, d), tx({ f: "anton", l: 44, t: y + 26, s: 300, c: hot, lh: 1.02, fw: 800, css: "letter-spacing:-.015em" }, d.md), tx({ f: "anton", l: 1010, t: y + 178, s: 104, c: ink, lh: 1, css: "transform:translate(-50%,-50%) rotate(90deg)" }, String(d.y)),
      tx({ f: "kai", l: 52, t: y + 346, s: 31, c: ink, w: 640, fh: 86, lh: 1.35 }, d.line), rows({ f: "arch", r: 52, t: y + 348, s: 19, c: ink, al: "right", lh: 1.7, css: "opacity:.66" }, [d.where, d.brand]));
  });
  add("glyph", "type", "一个字", "One Character", { mount: 1, water: .9, snow: 1, flower: .8, pet: .8, asia: .8, wood: .8, sky: .7, sure: 1, zh: .4 }, d => {
    const r = room(d, { top: 56, side: 56, foot: 452 }), y = r.F, hot = hsl(d.main, 30, clamp(d.main.s, 20, 70));
    return page(r.H, "#fcfbf8", ph(r, d), tx({ f: "song", l: 34, t: y - 6, s: 372, fwt: 900, c: hot, lh: 1.18 }, d.glyph), tx({ f: "cormi", l: 460, t: y + 66, s: 84, fw: 560, lh: 1.1 }, d.sceneEn), box({ l: 464, t: y + 182, w: 56, h: 5 }, `background:${hot}`),
      tx({ f: "song", l: 462, t: y + 214, s: 33, w: 540, fh: 104, lh: 1.55 }, d.line), tx({ f: "arch", l: 464, b: 56, s: 19, c: "#85837c" }, [d.meta, d.brand].filter(Boolean).join("  ·  ")));
  });

  // ---- journal
  add("taped", "note", "胶带便签", "Taped Note", { many: 1, pet: 1, food: .9, flower: .7, room: .7, old: .5 }, d => {
    const m = 20, r = room(d, { top: 92, side: 84, foot: 380 }), y = r.F, ink = "#2f2a26";
    return page(r.H, `#cfae84 ${grain(.13, "#5a3a18")}`, box({ l: r.x - m, t: r.y - m, w: r.w + 2 * m, h: r.h + 2 * m }, "background:#fffdf8;transform:rotate(-1deg);box-shadow:0 10px 26px rgba(60,35,10,.4)"), ph(r, d, "transform:rotate(-1deg)"), tape(r.x - 60, r.y - 24, 190, -38), tape(r.x + r.w - 130, r.y - 20, 190, 34, hsl(d.main, 78, clamp(d.main.s, 20, 60), .72)),
      tx({ f: "pen", l: 78, t: y + 54, s: 92, c: ink, fwt: 700, fw: 440, css: "transform:rotate(-2deg)" }, d.title), tx({ f: "pen", l: 84, t: y + 170, s: 44, c: ink, css: "transform:rotate(-2deg)" }, d.ymd), svg({ l: 78, t: y + 238, w: 330, h: 30 }, `<path d="M4 16q40-18 80 0t80 0 80 0 80-4" stroke="${hsl(d.main, 40, clamp(d.main.s, 40, 80))}" stroke-width="6" stroke-linecap="round"/>`),
      box({ l: 566, t: y + 36, w: 432, h: 296 }, "background:linear-gradient(160deg,#fff3a6,#ffe777);transform:rotate(2.4deg);box-shadow:0 12px 22px rgba(60,35,10,.32)", tx({ f: "pen", l: 34, t: 44, w: 366, s: 45, c: ink, fh: 214, lh: 1.24 }, d.line)), tx({ f: "arch", l: 84, b: 34, s: 17, c: "#6d5230" }, d.brand));
  });
  add("calendar", "note", "日历", "Calendar", { many: .9, pet: .8, food: .7, flower: .7, fest: .6, room: .6, snow: .4, need: ["date"] }, d => {
    const r = room(d, { top: 52, side: 52, foot: 470 }), y = r.F, first = new Date(Date.UTC(d.y, d.m - 1, 1)).getUTCDay(), n = new Date(Date.UTC(d.y, d.m, 0)).getUTCDate(), hot = "#d6402f", cw = 74, ch = 52, X = 1028 - 7 * cw, Y = y + 42;
    let g = d.t("日一二三四五六", "SMTWTFS").split("").map((s, i) => tx({ f: "arch", l: X + i * cw, w: cw, t: Y, s: 19, al: "center", c: i % 6 ? "#97989c" : hot, fwt: 600 }, s)).join("");
    for (let k = 1; k <= n; k++) { const i = (first + k - 1) % 7, j = Math.floor((first + k - 1) / 7), on = k === d.dd; if (on) g += svg({ l: X + i * cw + 6, t: Y + 34 + j * ch - 5, w: 62, h: 52 }, `<path d="M31 4C12 4 5 14 5 27s11 21 27 21 26-8 26-22S46 5 26 6" stroke="${hot}" stroke-width="4.5" stroke-linecap="round"/>`); g += tx({ f: "arch", l: X + i * cw, w: cw, t: Y + 38 + j * ch, s: 25, al: "center", c: on ? hot : i % 6 ? "#2c2d30" : hot, fwt: on ? 800 : 500 }, String(k)); }
    return page(r.H, "#fffefb", ph(r, d), tx({ f: "bodoni", l: 46, t: y + 14, s: 200, fwt: 500, lh: 1.05, css: "letter-spacing:-.04em" }, String(d.m)), tx({ f: "arch", l: 54, t: y + 226, s: 26, fwt: 600 }, d.zh ? `${d.y} 年` : `${d.mon} ${d.y}`), tx({ f: "kai", l: 54, t: y + 276, s: 28, c: "#4d4e52", w: 380, fh: 112, lh: 1.42 }, d.line), tx({ f: "arch", l: 54, b: 34, s: 17, c: "#9b9ca0" }, [d.town, d.brand].filter(Boolean).join(" · ")), g);
  });
  add("doodle", "note", "格子本", "Grid Notebook", { pet: 1, many: 1, food: .9, water: .6, wild: .7, flower: .6, light: .2 }, d => {
    const r = room(d, { top: 88, side: 88, foot: 360 }), y = r.F, ink = "#31415f", rnd = rng(d.seed), c = [hsl(d.main, 52, clamp(d.main.s, 45, 80)), "#ef7d57", "#4aa3a2", "#f2b632"]; let s = "";
    const star = (x, v, q, k) => `<path d="M${x} ${v - q}l${q * .3} ${q * .65} ${q * .7} ${q * .1}-${q * .5} ${q * .5} ${q * .12} ${q * .7}-${q * .62}-${q * .34}-${q * .62} ${q * .34} ${q * .12}-${q * .7}-${q * .5}-${q * .5} ${q * .7}-${q * .1}Z" stroke="${k}" stroke-width="4" stroke-linejoin="round"/>`;
    s += star(988, y + 46, 26, c[3]) + star(60, 52, 22, c[1]) + `<g stroke="${c[3]}" stroke-width="5" stroke-linecap="round"><circle cx="1004" cy="60" r="20"/>${[...Array(8)].map((_, i) => { const a = i * .785, q = 32 + rnd() * 4; return `<path d="M${(1004 + Math.cos(a) * q).toFixed(1)} ${(60 + Math.sin(a) * q).toFixed(1)}L${(1004 + Math.cos(a) * (q + 13)).toFixed(1)} ${(60 + Math.sin(a) * (q + 13)).toFixed(1)}"/>`; }).join("")}</g>`;
    s += `<path d="M930 ${r.H - 92}c-22-34-66-6-44 26 10 15 30 28 44 40 14-12 34-25 44-40 22-32-22-60-44-26Z" stroke="${c[1]}" stroke-width="5" stroke-linejoin="round"/>`;
    const co = (x, v, a) => `<path transform="translate(${x} ${v}) rotate(${a})" d="M-10 -10H58L-10 58Z" fill="${c[0]}" opacity=".9"/>`;
    return page(r.H, `repeating-linear-gradient(0deg,rgba(90,140,190,.2) 0 1.5px,transparent 1.5px 36px),repeating-linear-gradient(90deg,rgba(90,140,190,.2) 0 1.5px,transparent 1.5px 36px),#fffdf6`, box({ l: r.x - 10, t: r.y - 10, w: r.w + 20, h: r.h + 20 }, "background:#fff;box-shadow:0 6px 18px rgba(30,50,80,.2)"), ph(r, d), svg({ l: 0, t: 0, w: 1080, h: r.H }, s + co(r.x, r.y, 0) + co(r.x + r.w, r.y, 90) + co(r.x + r.w, r.F, 180) + co(r.x, r.F, 270)),
      tx({ f: "pen", l: 88, t: y + 34, s: 96, c: ink, fwt: 700, fw: 640 }, d.title), svg({ l: 88, t: y + 142, w: 420, h: 22 }, `<path d="M4 12q50-12 100-2t100 0 100-2 104 4" stroke="${c[0]}" stroke-width="7" stroke-linecap="round" opacity=".75"/>`), tx({ f: "pen", l: 90, t: y + 182, s: 44, c: ink, w: 740, fh: 108, lh: 1.22 }, d.line), tx({ f: "pen", l: 92, b: 34, s: 28, c: "#7e8aa0" }, [d.ymd, d.brand].filter(Boolean).join("  ")));
  });

  // ---- occasions
  add("birthday", "fest", "生日", "Birthday", { many: .25, base: -.7 }, d => {
    const r = room(d, { top: 96, side: 96, foot: 356 }), y = r.F, rnd = rng(d.seed), p = ["#ff6f61", "#ffc145", "#3fb8af", "#5b7fdb", "#f78fb3"]; let s = "";
    for (let i = 0; i < 190; i++) { const x = rnd() * 1080, v = rnd() * r.H, k = p[Math.floor(rnd() * 5)], a = rnd() * 360; if (x > r.x - 26 && x < r.x + r.w + 26 && v > r.y - 26 && v < y + 26) continue; if (v > y && x > 130 && x < 950 && v < r.H - 30) continue; s += rnd() < .6 ? `<rect x="-6" y="-11" width="12" height="22" rx="2" fill="${k}" transform="translate(${x.toFixed(0)} ${v.toFixed(0)}) rotate(${a.toFixed(0)})"/>` : rnd() < .5 ? `<circle cx="${x.toFixed(0)}" cy="${v.toFixed(0)}" r="8" fill="${k}"/>` : `<path transform="translate(${x.toFixed(0)} ${v.toFixed(0)}) rotate(${a.toFixed(0)})" d="M-16 0q8-14 16 0t16 0" stroke="${k}" stroke-width="5" stroke-linecap="round"/>`; }
    return page(r.H, "#fff6e9", svg({ l: 0, t: 0, w: 1080, h: r.H }, s), box({ l: r.x - 16, t: r.y - 16, w: r.w + 32, h: r.h + 32 }, "background:#fff;border-radius:10px;box-shadow:0 12px 34px rgba(150,80,30,.22)"), ph(r, d, "border-radius:4px"), tx({ f: d.zh ? "brush" : "pen", l: 540, t: y + 48, s: 140, c: "#e8503f", fwt: 700, fw: 800, lh: 1.1, css: "transform:translateX(-50%)" }, d.t("生日快乐", "Happy Birthday")),
      tx({ f: "kai", l: 170, w: 740, t: y + 216, s: 31, c: "#6b4a35", al: "center", fh: 82, lh: 1.4, css: "text-wrap:balance" }, d.line), tx({ f: "arch", l: 0, w: 1080, b: 30, s: 18, c: "#b08a6d", al: "center" }, [d.ymd, d.brand].filter(Boolean).join("  ·  ")));
  });
  add("since", "fest", "那天", "Since That Day", { many: .6, one: .5, base: -.25, need: ["date", "past"] }, d => {
    const r = room(d, { top: 64, side: 64, foot: 420 }), y = r.F, g = d.main, bg = hsl(g, 11, clamp(g.s * .5, 6, 30)), c = "#f3ead8", hot = hsl(g, 74, clamp(g.s, 26, 70));
    return page(r.H, bg, ph(r, d), tx({ f: "kai", l: 66, t: y + 46, s: 30, c }, d.t("从那天到今天，已经", "Since that day")), tx({ f: "bodoni", l: 58, t: y + 78, s: 190, c: hot, fwt: 500, lh: 1.12, css: "letter-spacing:-.03em", raw: 1, fw: 960 }, `${d.days.toLocaleString("en-US")}<span class="kai" style="font-size:.27em;letter-spacing:0;margin-left:.3em;color:${c}">${d.t("天", d.days === 1 ? "day" : "days")}</span>`),
      box({ l: 66, t: y + 306, w: 948, h: 1.5 }, "background:rgba(243,234,216,.3)"), tx({ f: "kai", l: 66, t: y + 326, s: 28, c, w: 600, fh: 78, lh: 1.35 }, d.line), rows({ f: "arch", r: 66, t: y + 326, s: 19, c, al: "right", lh: 1.75, css: "opacity:.66" }, [[d.town, d.ymd].filter(Boolean).join("  "), d.brand]));
  });
  add("spring", "fest", "春节", "Spring Festival", { asia: .3, food: .25, many: .25, base: -.7 }, d => {
    const r = room(d, { top: 84, side: 84, foot: 392 }), y = r.F, gd = "linear-gradient(176deg,#fff0c2 8%,#eec56f 48%,#c98f35 96%)", g = "#e6b95f"; let s = "";
    for (const [cx, k] of [[0, 1], [1080, -1]]) for (let i = 0; i < 5; i++) s += `<path d="M${cx} ${r.H - 30 - i * 46}q${k * 60}-46 ${k * 120} 0t${k * 120} 0" stroke="${g}" stroke-width="4" opacity="${.5 - i * .08}"/>`;
    return page(r.H, `radial-gradient(circle at 50% 45%,#c92a26,#981016)`, box({ l: 0, t: 0, w: 1080, h: r.H }, `background:${grain(.05)}`), svg({ l: 0, t: 0, w: 1080, h: r.H }, s), box({ l: r.x - 8, t: r.y - 8, w: r.w + 16, h: r.h + 16 }, `background:${g}`), box({ l: r.x - 3, t: r.y - 3, w: r.w + 6, h: r.h + 6 }, "background:#981016"), ph(r, d),
      box({ l: 118, t: y + 88, w: 168, h: 168 }, `transform:rotate(45deg);background:${g};box-shadow:0 10px 24px rgba(60,0,0,.4)`), box({ l: 128, t: y + 98, w: 148, h: 148 }, "transform:rotate(45deg);background:#c0201d"), tx({ f: "brush", l: 102, w: 200, t: y + 106, s: 118, al: "center", c: "#ffe2a0", lh: 1.1 }, "福"),
      tx({ f: d.zh ? "brush" : "corm", l: 372, t: y + 66, s: d.zh ? 142 : 88, fw: 640, fwt: d.zh ? 400 : 600, lh: 1.15, css: `background:${gd};-webkit-background-clip:text;background-clip:text;color:transparent` }, d.t("新春大吉", "Happy Spring Festival")), tx({ f: "kai", l: 376, t: y + 232, s: 29, c: "#ffe9c0", w: 620, fh: 82, lh: 1.4 }, d.line), tx({ f: "arch", r: 84, b: 34, s: 18, c: "rgba(255,226,176,.75)" }, [d.ym, d.brand].filter(Boolean).join("  ·  ")));
  });

  // ---------------------------------------------------------------- which suits the photo
  const able = (t, d) => (t.fit.need || []).every(n => n === "place" ? d.hasPlace : n === "date" ? d.hasDate : n === "coord" ? !!d.coord : n === "camera" ? !!d.camera : n === "past" ? d.days > 30 : true);
  function score(t, d) {
    const f = t.fit; let s = f.base || 0, w = 0;
    d.scenes.slice(0, 4).forEach(x => { const k = SCENES[x.scene]; if (k) { s += x.share * (f[k[3]] || 0) + (x.scene === "fog" ? x.share * (f.fog || 0) : 0); w += x.share; } });
    if (w < .3) s += .3 * ((f.sky || 0) + (f.room || 0) + (f.city || 0)) / 3;
    if (f.o) s += (f.o === "l" ? d.ratio >= 1.2 : d.ratio < 1) ? .22 : -.25;
    if (f.dark) s += d.tone < 42 ? f.dark : d.tone > 62 ? -f.dark * .5 : 0;
    if (f.light) s += d.tone > 58 ? f.light : 0;
    if (f.zh) s += d.zh ? .15 * f.zh : -.5;
    if (f.sure && !d.sure) s -= .6;
    if (f.need) s += .08;                                             // what it asks for is there: it has something to say
    return s;
  }
  // best first; at most two of a kind among the first seven
  function rank(d) {
    const all = T.filter(t => able(t, d)).map(t => ({ t, s: score(t, d) })).sort((a, b) => b.s - a.s), out = [], left = [], n = {};
    for (const x of all) { if (out.length < 7 && (n[x.t.cat] || 0) < 2) { out.push(x.t); n[x.t.cat] = (n[x.t.cat] || 0) + 1; } else left.push(x.t); }
    return out.concat(left);
  }

  // ---------------------------------------------------------------- drawing
  // words made smaller until they fit their room (after the fonts are there)
  function settle(el) {
    for (const e of el.querySelectorAll("[data-fw],[data-fh]")) {
      const full = +(e.dataset.fs || (e.dataset.fs = parseFloat(e.style.fontSize))), fw = +e.dataset.fw, fh = +e.dataset.fh;
      e.style.fontSize = full + "px";
      for (let s = full; s > 9 && ((fw && e.offsetWidth > fw) || (fh && e.offsetHeight > fh)); s -= Math.max(.5, s * .03)) e.style.fontSize = s + "px";
    }
  }
  const byId = id => T.find(t => t.id === id);
  function mount(el, id, d, width) {
    const p = byId(id).draw(d), k = width / 1080;
    el.style.width = width + "px"; el.style.height = p.H * k + "px"; el.style.overflow = "hidden"; el.style.position = "relative";
    el.innerHTML = `<div class="kc" style="height:${p.H}px;background:${p.bg.replace(/"/g, "&quot;")};transform:scale(${k});transform-origin:0 0">${p.body}</div>`;
    settle(el);
    requestAnimationFrame(() => document.fonts.ready.then(() => settle(el)));      // again with the real fonts, when they were not there yet
    return p.H;
  }
  // The photo's own colours: up to six, by k-means over a small copy, in Lab: [{h, s, l, n: share}], and its mean lightness
  function palette(img) {
    const g = document.createElement("canvas"); g.width = g.height = 64;
    const c = g.getContext("2d", { willReadFrequently: true }); c.drawImage(img, 0, 0, 64, 64);
    const q = c.getImageData(0, 0, 64, 64).data, pts = [], lin = v => (v /= 255) <= .04045 ? v / 12.92 : Math.pow((v + .055) / 1.055, 2.4), f = t => t > .008856 ? Math.cbrt(t) : 7.787 * t + 16 / 116;
    for (let i = 0; i < q.length; i += 4) { const r = lin(q[i]), e = lin(q[i + 1]), b = lin(q[i + 2]), X = f((.4124 * r + .3576 * e + .1805 * b) / .9505), Y = f(.2126 * r + .7152 * e + .0722 * b), Z = f((.0193 * r + .1192 * e + .9505 * b) / 1.089); pts.push([116 * Y - 16, 500 * (X - Y), 200 * (Y - Z), q[i], q[i + 1], q[i + 2]]); }
    const D = (a, b) => (a[0] - b[0]) ** 2 * .6 + (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2; let cs = [pts[2080]], n;
    while (cs.length < 9) { let m = -1, best; for (const p of pts) { const e = Math.min(...cs.map(z => D(p, z))); if (e > m) { m = e; best = p; } } cs.push(best); }
    for (let it = 0; it < 10; it++) { const s = cs.map(() => [0, 0, 0, 0, 0, 0, 0]); for (const p of pts) { let k = 0, m = 1e9; for (let i = 0; i < cs.length; i++) { const e = D(p, cs[i]); if (e < m) { m = e; k = i; } } for (let i = 0; i < 6; i++) s[k][i] += p[i]; s[k][6]++; } cs = cs.map((o, i) => s[i][6] ? s[i].slice(0, 6).map(v => v / s[i][6]) : o); n = s.map(v => v[6] / pts.length); }
    const all = cs.map((z, i) => ({ z, n: n[i], v: Math.hypot(z[1], z[2]) })).filter(e => e.n > .006), out = [];
    while (out.length < 6 && all.length) { let bi = 0, bs = -1; all.forEach((e, i) => { const far = out.length ? Math.min(...out.map(o => Math.sqrt(D(o.z, e.z)))) : 40, w = (Math.sqrt(e.n) + e.v / 60) * Math.min(far, 45); if (w > bs) { bs = w; bi = i; } }); const e = all.splice(bi, 1)[0]; if (!out.length || Math.min(...out.map(o => Math.sqrt(D(o.z, e.z)))) > 9) out.push(e); }
    const H = (r, e, b) => { r /= 255; e /= 255; b /= 255; const x = Math.max(r, e, b), m = Math.min(r, e, b), k = x - m, l = (x + m) / 2; if (k < .004) return [0, 0, l * 100]; return [60 * (x === r ? ((e - b) / k + 6) % 6 : x === e ? (b - r) / k + 2 : (r - e) / k + 4), k / (1 - Math.abs(2 * l - 1)) * 100, l * 100]; };
    return out.map(e => { const [h, s, l] = H(e.z[3], e.z[4], e.z[5]); return { h, s, l, n: e.n }; });
  }

  // KairoFrame's side: the poster at twice the size, the photo resampled once at its exact size and lightly sharpened
  async function final(el, id, d) {
    const K = 2, img = new Image(); img.src = d.src; await img.decode();
    mount(el, id, d, 1080 * K);
    const need = new Set(); for (const e of el.querySelectorAll("*")) { const s = getComputedStyle(e).fontFamily; for (const m of s.matchAll(/kp-[a-z-]+/g)) need.add(m[0]); }
    for (const e of el.querySelectorAll("text")) need.add("kp-arch");
    const words = el.textContent;
    await Promise.all([...need].map(f => document.fonts.load(`400 40px "${f}"`, words).catch(() => {}))); await document.fonts.ready;
    settle(el);
    for (const p of el.querySelectorAll("img.ph")) {
      const w = Math.round(p.offsetWidth * K), h = Math.round(p.offsetHeight * K), cv = document.createElement("canvas"); cv.width = w; cv.height = h; cv.className = "ph"; cv.style.cssText = p.style.cssText;
      const c = cv.getContext("2d"); c.drawImage(await createImageBitmap(img, { resizeWidth: w, resizeHeight: h, resizeQuality: "high" }), 0, 0);
      if (w < img.naturalWidth * .98) { const D = c.getImageData(0, 0, w, h), A = D.data, B = new Uint8ClampedArray(A), row = w * 4; for (let y = 1; y < h - 1; y++) for (let i = y * row + 4, e = (y + 1) * row - 4; i < e; i++) if ((i & 3) !== 3) A[i] = B[i] + .14 * (4 * B[i] - B[i - 4] - B[i + 4] - B[i - row] - B[i + row]); c.putImageData(D, 0, 0); }
      p.replaceWith(cv);
    }
    await Promise.all([...el.querySelectorAll("img")].map(i => i.decode().catch(() => {})));
  }
  return { css, cats, list: T, data, rank, mount, palette, final, byId, settle };
})();
