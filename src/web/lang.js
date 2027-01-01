// lang.js — the languages of the page, the small posters and the journey film: zh (the source's own text), en (beside it in
// the source), tw (Traditional Chinese, lang_tw.js: made by tools/make_lang.js) and ja (lang_ja.js). Served, and written
// beside KairoFrame's pages, after those two in one file. lang.cpp does the same for the program, from lang_tw.js.
const KL = (() => {
  "use strict";
  const dict = { tw: LANG_TW.text, ja: LANG_JA }, patterns = {};
  const pairs = s => { const m = new Map(), c = [...s]; for (let i = 0; i + 1 < c.length; i += 2) m.set(c[i], c[i + 1]); return m; };
  const chars = pairs(LANG_TW.chars), japanese = pairs(LANG_TW.japanese), back = new Map(), inPlaces = new Map([...chars, ...pairs(LANG_TW.places)]);
  for (const [a, b] of chars) if (!back.has(b)) back.set(b, a);
  const phrases = new Map(LANG_TW.phrases.split("|").map(x => x.split("="))), longest = Math.max(...[...phrases.keys()].map(k => k.length));
  const lands = new Map(LANG_TW.lands.split("|").map(x => { const [en, tw, ja] = x.split("="); return [en, { tw, ja }]; }));
  const each = (s, m) => [...s].map(c => m.get(c) || c).join("");
  // simplified to traditional: the longest known phrase first, then character by character
  function trad(s) {
    let o = "";
    for (let i = 0; i < s.length;) {
      let n = Math.min(longest, s.length - i);
      for (; n > 1; n--) { const p = phrases.get(s.substr(i, n)); if (p !== undefined) { o += p; break; } }
      if (n > 1) { i += n; continue; }
      const c = String.fromCodePoint(s.codePointAt(i)); o += chars.get(c) || c; i += c.length;
    }
    return o;
  }
  // a text with things filled in: the pattern it came from, found by what stands around them
  function filled(lang, s) {
    const list = patterns[lang] || (patterns[lang] = Object.keys(dict[lang]).filter(k => k.includes("{0}"))
      .sort((a, b) => b.replace(/\{\d\}/g, "").length - a.replace(/\{\d\}/g, "").length)
      .map(k => { const order = []; return { re: new RegExp("^" + k.split(/(\{\d\})/).map(p => /^\{\d\}$/.test(p) ? (order.push(p), "([\\s\\S]*?)") : p.replace(/[.*+?^${}()|[\]\\]/g, "\\$&")).join("") + "$"), order, to: dict[lang][k] }; }));
    for (const p of list) { const m = p.re.exec(s); if (m) return p.to.replace(/\{\d\}/g, x => m[1 + p.order.indexOf(x)]); }
    return null;
  }
  function t(lang, zh, en) {
    if (lang === "en") return en;
    if (lang === "zh" || zh === "") return zh;
    if (Object.prototype.hasOwnProperty.call(dict[lang], zh)) return dict[lang][zh];
    const f = filled(lang, zh);
    return f !== null ? f : lang === "tw" ? trad(zh) : en;
  }
  // a place, from its two names in the catalogue: "京都 · 京都府 · 日本" and "Kyoto, Kyoto, Japan"
  function place(lang, zh, en) {
    zh = zh || ""; en = en || "";
    if (lang === "en") return en || zh;
    if (lang === "zh" || !zh) return zh || en;
    const e = en.split(", "), land = e[e.length - 1], known = lands.get(land), z = zh.split(" · ");
    if (lang === "ja") {
      // the characters of Japan, China and Taiwan can be read in Japanese; other places by their Latin names
      const own = /^(Japan|China|Taiwan|Hong Kong|Macao)$/.test(land), p = own || !en ? z.map(x => each(each(x, inPlaces), japanese)) : e;
      if (known) p[p.length - 1] = known.ja;
      return p.join(" · ");
    }
    const p = z.map(x => each(x, inPlaces));
    if (known) p[p.length - 1] = known.tw;
    return p.join(" · ");
  }
  const simple = s => each(s, back);                       // for the search by description, which reads simplified Chinese best
  return { t, trad, place, simple, html: { zh: "zh-CN", tw: "zh-TW", ja: "ja", en: "en" } };
})();
