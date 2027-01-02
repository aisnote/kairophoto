// ending.js — how a journey film ends: a line that sums the way up, over the whole route. journey.html uses it in the film
// and in the page's preview. A template:
//   {id, zh, en, place(g) -> {x, y: where the route's middle stands, as parts of the picture; zoom: 1 as it is, 2 half as
//   large}, build(el, d, g, k) -> draw(s, pts)}. One's own are files beside the films that call KP_ENDINGS.add(...): what
//   d, g and k hold is written down for them in .claude/skills/journey-ending/templates.md
//   el: an empty element as large as the film; d: {clauses: the line in the parts it is shown by, stats: [..], years, brand, lang};
//   g: {W, H, u (1 at 1080 px), tall, wide}; draw: s seconds after the camera has arrived, pts: the stops on the screen [[x, y]]
const KP_ENDINGS = (() => {
  "use strict";
  const clamp = (v, a, b) => Math.max(a, Math.min(b, v)), ramp = (t, a, d) => clamp((t - a) / d, 0, 1), ease = t => 1 - Math.pow(1 - t, 3);
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
  const seeded = s => () => { s = (s + 0x6D2B79F5) | 0; let t = Math.imul(s ^ (s >>> 15), 1 | s); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
  // a line breaks where it breathes; each part comes in after the one before
  const clauses = s => s.split("\n").flatMap((l, i, all) => l.split(/(?<=[，。；：、！？])|(?<=[,;:.!?]) /).map(x => x.trim()).filter(Boolean).concat(i < all.length - 1 ? ["\n"] : []));
  const words = (d, gap) => d.clauses.map(c => c === "\n" ? "<br>" : `<span class="cl" style="display:inline-block;opacity:0">${esc(c)}</span>`).join(d.lang === "en" ? " " : gap || "");
  // as large as fits in w x h; a little smaller still when that keeps each part of the line on one line
  function fit(el, from, w, h) { for (let s = from; s > 12; s -= Math.max(1, s * .04)) { el.style.fontSize = s + "px"; if (el.scrollWidth <= w + 1 && el.offsetHeight <= h) break; }
    const size = parseFloat(el.style.fontSize), whole = () => [...el.querySelectorAll(".cl")].every(c => c.offsetHeight < 2.2 * parseFloat(el.style.fontSize));
    for (let s = size; s > size * .7 && !whole(); s -= Math.max(1, s * .03)) el.style.fontSize = s + "px";
    if (!whole()) el.style.fontSize = size + "px"; }
  const reveal = (el, s, from, u) => el.querySelectorAll(".cl").forEach((c, i) => { const p = ease(ramp(s, from + i * .55, .9)); c.style.opacity = p; c.style.transform = `translateY(${(1 - p) * 22 * u}px)`; });
  const div = (el, style, html) => { const e = document.createElement("div"); e.style.cssText = "position:absolute;" + style; e.innerHTML = html || ""; el.appendChild(e); return e; };

  const star = { id: "star", zh: "星图", en: "Starmap", place: g => ({ x: .5, y: g.tall ? .64 : .68, zoom: 1 }), build(el, d, g) {
    const { W, H, u, tall } = g, rnd = seeded(11), n = Math.round(260 * W * H / (1080 * 1920));
    const sky = div(el, "inset:0;background:linear-gradient(180deg,rgba(5,9,20,.94) 0%,rgba(5,9,20,.8) 34%,rgba(5,9,20,.42) 60%,rgba(5,9,20,.72) 100%)");
    const dots = Array.from({ length: n }, () => [rnd() * W, rnd() * H, (.8 + Math.pow(rnd(), 4) * 3.2) * u, rnd() * 6.28, .35 + rnd() * .6]);
    const svg = div(el, "inset:0", `<svg width="${W}" height="${H}" style="position:absolute;left:0;top:0;overflow:visible"></svg>`).firstChild;
    const top = H * (tall ? .165 : .09), w = W - 2 * (tall ? 96 : 130) * u;
    const line = div(el, `left:${(W - w) / 2}px;width:${w}px;top:${top}px;text-align:center;color:#fff6df;line-height:1.55;font-weight:600;text-wrap:balance;text-shadow:0 0 ${26 * u}px rgba(255,214,120,.35)`, words(d));
    line.className = d.lang === "en" ? "e-it" : "e-serif";
    fit(line, (tall ? 78 : 62) * u, w, H * (tall ? .25 : .27));
    const y = top + line.offsetHeight + 34 * u;
    const rule = div(el, `left:${W / 2}px;top:${y}px;width:${120 * u}px;height:${2 * u}px;margin-left:${-60 * u}px;background:#ffc94d`);
    const stats = div(el, `left:0;width:${W}px;top:${y + 26 * u}px;text-align:center;color:rgba(255,255,255,.78);font-size:${31 * u}px;line-height:1.6`, d.stats.map(x => `<span style="white-space:nowrap">${esc(x)}</span>`).join(" · "));
    stats.style.padding = `0 ${70 * u}px`; stats.style.boxSizing = "border-box"; stats.style.textWrap = "balance";
    const brand = div(el, `left:0;width:${W}px;bottom:${56 * u}px;text-align:center;color:rgba(255,255,255,.5);font-size:${25 * u}px`, esc(d.brand));
    return (s, pts) => {
      sky.style.opacity = ease(ramp(s, -.6, 1.2));
      const on = ramp(s, -.3, 1.2);
      let h = dots.map(([x, y, r, ph, o]) => `<circle cx="${x.toFixed(1)}" cy="${y.toFixed(1)}" r="${r.toFixed(2)}" fill="#fff" opacity="${(on * o * (.7 + .3 * Math.sin(s * 2 + ph))).toFixed(3)}"/>`).join("");
      // the route as a constellation: lit up stop after stop
      const lit = ease(ramp(s, .1, 2.4)) * pts.length;
      let path = ""; pts.forEach((p, i) => { if (i < lit) path += (i ? "L" : "M") + p[0].toFixed(1) + " " + p[1].toFixed(1); });
      h += `<path d="${path}" fill="none" stroke="#cfe0ff" stroke-width="${2 * u}" opacity=".5" stroke-linejoin="round"/>`;
      const small = pts.length > 60 ? .75 : pts.length > 25 ? .9 : 1;
      pts.forEach(([x, y], i) => { if (i >= lit) return; const k = (17 + 6 * Math.sin(s * 3 + i * 1.7)) * u * small * (1 + 1.4 * (1 - ramp(lit - i, 0, 3))), q = k * .16;
        h += `<path d="M${x} ${y - k}L${x + q} ${y - q}L${x + k} ${y}L${x + q} ${y + q}L${x} ${y + k}L${x - q} ${y + q}L${x - k} ${y}L${x - q} ${y - q}Z" fill="#fff3cf"/>`; });
      svg.innerHTML = h;
      reveal(line, s, .5, u);
      const t = .7 + .55 * d.clauses.length;
      rule.style.transform = `scaleX(${ease(ramp(s, t, .7))})`; stats.style.opacity = ease(ramp(s, t + .2, .8)); brand.style.opacity = ease(ramp(s, t + .5, .8));
    };
  } };

  const letter = { id: "letter", zh: "信笺", en: "Letter", place: g => g.wide ? { x: .25, y: .5, zoom: 1.75 } : g.tall ? { x: .5, y: .27, zoom: 1 } : { x: .5, y: .25, zoom: 1.25 }, build(el, d, g) {
    const { W, H, u, tall, wide } = g, w = wide ? W * .46 : W - 2 * 60 * u, square = !tall && !wide, pad = (square ? 42 : 62) * u, edge = 16 * u;
    const shade = div(el, "inset:0;background:linear-gradient(180deg,rgba(6,11,20,0) 20%,rgba(6,11,20,.55) 100%)");
    const card = div(el, `box-sizing:border-box;width:${w}px;${wide ? `right:${60 * u}px` : `left:${(W - w) / 2}px`};padding:${edge}px;border-radius:${8 * u}px;box-shadow:0 ${24 * u}px ${70 * u}px rgba(0,0,0,.55);
      background:repeating-linear-gradient(-45deg,#c0303a 0 ${26 * u}px,#fbf6ea ${26 * u}px ${52 * u}px,#2b558f ${52 * u}px ${78 * u}px,#fbf6ea ${78 * u}px ${104 * u}px)`);
    const paper = document.createElement("div"); card.appendChild(paper);
    paper.style.cssText = `position:relative;background:linear-gradient(170deg,#fdf9ee,#f5ecd9);padding:${pad}px ${pad}px ${pad * .75}px;min-height:${(tall ? 470 : wide ? 400 : 300) * u}px;box-sizing:border-box;display:flex;flex-direction:column`;
    const mark = document.createElement("div"); paper.appendChild(mark);
    const [y0, y1] = (d.years + "–").split("–");
    mark.style.cssText = `${square ? `position:absolute;right:${40 * u}px;top:${44 * u}px;` : "align-self:flex-end;"}width:${168 * u}px;height:${168 * u}px;margin:${-20 * u}px ${-16 * u}px ${6 * u}px 0;transform:rotate(-11deg)`;
    mark.innerHTML = `<svg viewBox="0 0 168 168" width="100%" height="100%" fill="none" stroke="#3a4a63" style="overflow:visible;display:block"><circle cx="84" cy="84" r="78" stroke-width="4"/><circle cx="84" cy="84" r="56" stroke-width="2"/>${square ? "" : `<path d="M-120 60q22-10 44 0t44 0 44 0M-120 84q22-10 44 0t44 0 44 0M-120 108q22-10 44 0t44 0 44 0" stroke-width="3"/>`}<text x="84" y="${y1 ? 78 : 94}" text-anchor="middle" font-size="27" font-weight="700" fill="#3a4a63" stroke="none">${esc(y0)}</text>${y1 ? `<text x="84" y="108" text-anchor="middle" font-size="27" font-weight="700" fill="#3a4a63" stroke="none">${esc(y1)}</text>` : ""}</svg>`;
    const line = document.createElement("div"); paper.appendChild(line);
    line.className = "e-pen"; line.style.cssText = `color:#27324a;line-height:1.5;flex:1;text-wrap:balance;position:relative`; line.innerHTML = words(d);
    if (square) line.style.paddingRight = 210 * u + "px";
    fit(line, (d.lang === "en" ? 86 : 74) * (square ? .78 : 1) * u, w - 2 * (pad + edge), (tall ? 470 : wide ? 420 : 250) * u);
    const foot = document.createElement("div"); paper.appendChild(foot);
    foot.style.cssText = `margin-top:${(square ? 20 : 30) * u}px;padding-top:${(square ? 14 : 20) * u}px;border-top:${2 * u}px solid rgba(39,50,74,.22);color:#5d6780;font-size:${27 * u}px;line-height:1.6`;
    foot.innerHTML = d.stats.slice(1).map(x => `<span style="white-space:nowrap">${esc(x)}</span>`).join(" · ") + (d.brand ? `<div style="opacity:.7;font-size:.85em">${esc(d.brand)}</div>` : "");
    const h = card.offsetHeight; card.style.top = (tall ? H - h - 110 * u : wide ? (H - h) / 2 : H - h - 50 * u) + "px";
    return s => {
      shade.style.opacity = ramp(s, -.4, 1);
      const p = ease(ramp(s, -.1, 1)); card.style.opacity = ramp(s, -.1, .4); card.style.transform = `translateY(${(1 - p) * 260 * u}px) rotate(${(1 - p) * 5 - 1.2}deg)`;
      reveal(line, s, .9, u * .5);
      const t = ramp(s, 1 + .55 * d.clauses.length, .28);                        // the postmark comes down last
      mark.style.opacity = t * .85; mark.style.transform = `rotate(-11deg) scale(${1 + (1 - ease(t)) * .9})`; foot.style.opacity = ease(ramp(s, 1.2, .9));
    };
  } };

  const credits = { id: "credits", zh: "电影字幕", en: "Credits", place: g => ({ x: .5, y: g.tall ? .2 : .5, zoom: g.tall ? 1 : 1.1 }), build(el, d, g) {
    const { W, H, u, tall } = g;
    const dark = div(el, tall ? "inset:0;background:linear-gradient(180deg,rgba(0,0,0,.35) 0%,rgba(0,0,0,.55) 24%,#000 42%)" : "inset:0;background:rgba(0,0,0,.8)");
    const bars = [0, 1].map(i => div(el, `left:0;width:${W}px;height:${H * (tall ? .05 : .09)}px;background:#000;${i ? "bottom:0" : "top:0"}`));
    const w = W - 2 * (tall ? 90 : 150) * u, top = H * (tall ? .43 : .17);
    const line = div(el, `left:${(W - w) / 2}px;width:${w}px;top:${top}px;text-align:center;color:#f4efe4;line-height:1.6;text-wrap:balance`, words(d));
    line.className = d.lang === "en" ? "e-it" : "e-serif";
    fit(line, (tall ? 70 : 58) * u, w, H * (tall ? .2 : .3));
    const y = top + line.offsetHeight + (tall ? 90 : 52) * u, gap = 26 * u, fs = (tall ? 32 : 29) * u;
    const rows = d.rows.map(([a, b], i) => div(el, `left:0;width:${W}px;top:${y + i * fs * 1.95}px;font-size:${fs}px;line-height:1.5;color:#f4efe4`,
      `<span style="position:absolute;right:${W / 2 + gap}px;white-space:nowrap;color:rgba(244,239,228,.55)">${esc(a)}</span><span style="position:absolute;left:${W / 2 + gap}px;white-space:nowrap">${esc(b)}</span>`));
    const brand = div(el, `left:0;width:${W}px;bottom:${H * (tall ? .065 : .11)}px;text-align:center;color:rgba(244,239,228,.4);font-size:${23 * u}px`, esc(d.brand));
    return s => {
      dark.style.opacity = ease(ramp(s, -.6, 1.3));
      bars.forEach((b, i) => { b.style.transform = `translateY(${(1 - ease(ramp(s, -.5, 1))) * (i ? 100 : -100)}%)`; });
      reveal(line, s, .6, u * .6);
      const t = 1 + .55 * d.clauses.length;
      rows.forEach((r, i) => { const p = ease(ramp(s, t + i * .22, .8)); r.style.opacity = p; r.style.transform = `translateY(${(1 - p) * 30 * u}px)`; });
      brand.style.opacity = ramp(s, t + 1.2, .8);
    };
  } };

  const numbers = { id: "numbers", zh: "数字", en: "Numbers", place: g => ({ x: .5, y: g.tall ? .7 : .6, zoom: 1 }), build(el, d, g) {
    const { W, H, u, tall } = g, x = 84 * u, w = W - 2 * x;
    const dark = div(el, `inset:0;background:linear-gradient(180deg,rgba(7,13,25,.96) 0%,rgba(7,13,25,.86) ${tall ? 48 : 60}%,rgba(7,13,25,.45) 100%)`);
    const big = d.km >= 1000 ? { n: d.kmNumber, unit: d.kmUnit } : { n: d.cities, unit: d.rows.find(r => r[2] === "cities")[0] };
    const num = n => String(n).replace(/\B(?=(\d{3})+(?!\d))/g, ",");
    let y = H * (tall ? .13 : .1);
    const fs = (tall ? 250 : 210) * u;
    const main = div(el, `left:${x}px;top:${y}px;white-space:nowrap;color:#ffc94d;line-height:1`, `<span class="e-num" style="font-size:${fs}px;font-variant-numeric:tabular-nums">${num(big.n)}</span><span style="font-size:${48 * u}px;color:#fff;margin-left:${20 * u}px">${esc(big.unit)}</span>`);
    if (main.offsetWidth > w) main.firstChild.style.fontSize = fs * (w - 260 * u) / (main.offsetWidth - 260 * u) + "px";
    const count = main.firstChild;
    y += main.offsetHeight + 26 * u;
    const less = d.rows.filter(r => r[2] !== "km" && r[2] !== "top" && !(d.km < 1000 && r[2] === "cities"));
    const small = div(el, `left:${x}px;top:${y}px;display:flex;gap:${56 * u}px;color:#fff`, less.map(r => `<div><div class="e-num" style="font-size:${66 * u}px;line-height:1.15">${esc(r[3])}</div><div style="font-size:${27 * u}px;color:rgba(255,255,255,.6)">${esc(r[0])}</div></div>`).join(""));
    y += small.offsetHeight + 46 * u;
    const line = div(el, `left:${x}px;width:${w}px;top:${y}px;color:#eef2fa;line-height:1.55;border-left:${5 * u}px solid #ffc94d;padding-left:${30 * u}px;box-sizing:border-box;text-wrap:balance`, words(d));
    line.className = d.lang === "en" ? "e-it" : "e-serif";
    fit(line, (tall ? 60 : 46) * u, w, H * (tall ? .22 : .24));
    const brand = div(el, `right:${x}px;bottom:${56 * u}px;color:rgba(255,255,255,.5);font-size:${25 * u}px`, esc(d.brand));
    return s => {
      dark.style.opacity = ease(ramp(s, -.6, 1.1)); main.style.opacity = ramp(s, -.1, .4);
      count.textContent = num(Math.round(big.n * ease(ramp(s, 0, 1.7))));
      [...small.children].forEach((c, i) => { const p = ease(ramp(s, .9 + i * .2, .7)); c.style.opacity = p; c.style.transform = `translateY(${(1 - p) * 24 * u}px)`; });
      line.style.borderLeftColor = `rgba(255,201,77,${ramp(s, 1.4, .5)})`; reveal(line, s, 1.5, u); brand.style.opacity = ramp(s, 2.6, .8);
    };
  } };

  // fireworks over the route, last year's figures turning into the new one's
  const newyear = { id: "newyear", zh: "新年烟花", en: "New Year", place: g => ({ x: .5, y: g.tall ? .79 : .74, zoom: 1 }), build(el, d, g) {
    const { W, H, u, tall } = g, rnd = seeded(27), turn = 1.5;
    const dark = div(el, "inset:0;background:linear-gradient(180deg,rgba(6,8,26,.97) 0%,rgba(9,10,34,.93) 45%,rgba(9,12,34,.5) 72%,rgba(6,8,26,.72) 100%)");
    const cv = document.createElement("canvas"); cv.width = W; cv.height = H; cv.style.cssText = "position:absolute;left:0;top:0"; el.appendChild(cv);
    const c = cv.getContext("2d");
    // when, where, how large, which colour; the large ones as the year turns, some still open at the very end
    const plan = [[.35, .2, .2, .7, 205], [turn, .5, .2, 1.35, 44], [turn + .16, .17, .13, 1, 350], [turn + .3, .84, .15, 1.05, 190], [turn + .75, .3, .33, .8, 285], [turn + .95, .74, .34, .85, 44], [3.2, .12, .3, .95, 150], [3.6, .88, .1, 1, 330], [4.2, .5, .1, 1.1, 205],
      [4.7, .2, .18, .95, 44], [5.1, .82, .28, .9, 265], [5.7, .14, .36, .8, 20], [5.95, .6, .14, 1.15, 44], [6.25, .86, .2, 1, 350], [6.45, .22, .12, 1.05, 190]];
    const fire = plan.map(([t, x, y, r, h]) => ({ t, x: x * W, y: y * H * (tall ? 1 : 1.25), r: r * 250 * u, h, p: Array.from({ length: Math.round(150 * Math.min(1.25, r)) }, () => { const a = rnd() * 6.2832, z = rnd() * 2 - 1; return [Math.cos(a) * Math.sqrt(1 - z * z), Math.sin(a) * Math.sqrt(1 - z * z), .82 + .3 * rnd(), rnd() * 6.28, (rnd() - .5) * 26]; }) }));
    const gold = "background:linear-gradient(178deg,#fff6d6 12%,#ffd873 46%,#e09a2f 92%);-webkit-background-clip:text;background-clip:text;color:transparent";
    let y = H * (tall ? .105 : .075);
    const hi = div(el, `left:0;width:${W}px;top:${y}px;text-align:center;white-space:nowrap;line-height:1.25;font-size:${(tall ? 108 : 78) * u}px;font-weight:700;${gold};-webkit-text-stroke:${1.6 * u}px #ffd873`, "Happy New Year"); hi.className = "e-it";
    y += hi.offsetHeight + 6 * u;
    const fs = (tall ? 330 : 218) * u, now = String(d.newYear), was = String(d.newYear - 1);
    const year = div(el, `left:0;width:${W}px;top:${y}px;text-align:center;white-space:nowrap;line-height:1.16;font-size:${fs}px;letter-spacing:.02em`,
      [...now].map((x, i) => `<span class="yd" style="display:inline-block;overflow:hidden;height:1.16em;vertical-align:top"><span style="display:block">${[was[i], x].map(z => `<span style="display:block;height:1.16em;${gold}">${z}</span>`).join("")}</span></span>`).join(""));
    year.className = "e-num";
    y += fs * 1.16 + (tall ? 44 : 20) * u;
    const w = W - 2 * (tall ? 96 : 150) * u;
    const line = div(el, `left:${(W - w) / 2}px;width:${w}px;top:${y}px;text-align:center;color:#fff3dc;line-height:1.55;font-weight:600;text-wrap:balance;text-shadow:0 ${2 * u}px ${16 * u}px rgba(5,6,22,.9)`, words(d));
    line.className = d.lang === "en" ? "e-it" : "e-serif";
    fit(line, (tall ? 62 : 46) * u, w, H * (tall ? .17 : .2));
    y += line.offsetHeight + 26 * u;
    const foot = div(el, `left:0;width:${W}px;top:${y}px;text-align:center;box-sizing:border-box;padding:0 ${60 * u}px;color:rgba(255,255,255,.74);font-size:${29 * u}px;line-height:1.6;text-wrap:balance;text-shadow:0 0 ${12 * u}px #06081a`, d.stats.map(x => `<span style="white-space:nowrap">${esc(x)}</span>`).join(" · "));
    const brand = div(el, `left:0;width:${W}px;bottom:${52 * u}px;text-align:center;color:rgba(255,255,255,.5);font-size:${25 * u}px`, esc(d.brand));
    const at = (b, q, a) => { const k = b.r * q[2] * (1 - Math.exp(-2.9 * a)); return [b.x + q[0] * k, b.y + q[1] * k + 62 * u * a * a]; };
    return s => {
      dark.style.opacity = ease(ramp(s, -.6, 1.1));
      c.clearRect(0, 0, W, H); c.globalCompositeOperation = "lighter"; c.lineCap = "round";
      for (const b of fire) {
        const a = s - b.t;
        if (a > -.75 && a < 0) {                                  // the rocket going up
          const p = ease(1 + a / .75), y0 = H * .8, yy = y0 + (b.y - y0) * p, y1 = y0 + (b.y - y0) * ease(Math.max(0, 1 + (a - .09) / .75));
          c.strokeStyle = `hsla(${b.h},90%,80%,${.75 * (1 - p * .5)})`; c.lineWidth = 4 * u; c.beginPath(); c.moveTo(b.x, y1); c.lineTo(b.x, yy); c.stroke();
        } else if (a >= 0 && a < 2.1) {
          if (a < .5) { const g1 = c.createRadialGradient(b.x, b.y, 0, b.x, b.y, b.r * 1.5), o = .5 * (1 - a / .5); g1.addColorStop(0, `hsla(${b.h},100%,78%,${o})`); g1.addColorStop(1, `hsla(${b.h},100%,50%,0)`); c.fillStyle = g1; c.fillRect(b.x - b.r * 1.5, b.y - b.r * 1.5, b.r * 3, b.r * 3); }
          const o = Math.pow(1 - a / 2.1, 1.25);
          for (const q of b.p) {
            const [x, yy] = at(b, q, a), [x1, y1] = at(b, q, Math.max(0, a - .05 - .17 * Math.exp(-a))), tw = a > .9 ? .55 + .45 * Math.sin(s * 23 + q[3]) : 1;
            c.strokeStyle = `hsla(${b.h + q[4]},100%,${72 + 16 * (1 - a / 2.1)}%,${o * tw})`; c.lineWidth = (5.2 - 1.6 * a) * u; c.beginPath(); c.moveTo(x1, y1); c.lineTo(x, yy); c.stroke();
          }
        }
      }
      c.globalCompositeOperation = "source-over";
      const h = ease(ramp(s, -.1, .9)); hi.style.opacity = h; hi.style.transform = `translateY(${(1 - h) * 30 * u}px)`;
      year.style.opacity = ramp(s, .1, .6);
      const jump = ramp(s, turn, .5); year.style.transform = `scale(${1 + .09 * Math.sin(Math.PI * jump)})`;
      year.querySelectorAll(".yd").forEach((x, i) => { const p = now[i] === was[i] ? 1 : clamp((s - turn + .28) / .55, 0, 1), q = p * p * (3 - 2 * p); x.firstChild.style.transform = `translateY(${-50 * q}%)`; });
      reveal(line, s, 2, u);
      const t = 2.2 + .55 * d.clauses.length; foot.style.opacity = ease(ramp(s, t, .8)); brand.style.opacity = ramp(s, t + .3, .8);
    };
  } };

  // the figures under the line (the distance rounded as in endings.cpp: both may stand there)
  function stats(J) {
    const T = (zh, en) => KL.t(J.lang, zh, en), f = J.facts, n = x => String(x).replace(/\B(?=(\d{3})+(?!\d))/g, ","), km = f.km;
    const far = km < 1000 ? "" : km >= 10000 && J.lang !== "en" ? T(`约 ${Math.round(km / 10000)} 万公里`, "") : T(`约 ${n(Math.round(km / 1000) * 1000)} 公里`, `about ${n(km >= 10000 ? Math.round(km / 10000) * 10000 : Math.round(km / 1000) * 1000)} km`);
    return [J.facts.years_text, far || null, T(`${J.cities} 座城市`, `${J.cities} ${J.cities === 1 ? "city" : "cities"}`), T(`${J.countries} 个国家`, `${J.countries} ${J.countries === 1 ? "country" : "countries"}`)].filter(Boolean);
  }
  // the same as rows: [label, value, which, the figure alone]
  function rows(J) {
    const T = (zh, en) => KL.t(J.lang, zh, en), f = J.facts, all = stats(J), r = [[T("年份", "Years"), J.facts.years_text, "years", J.facts.years_text]];
    if (f.km >= 1000) r.push([T("路程", "Distance"), all[1], "km"]);
    r.push([T("城市", "Cities"), String(J.cities), "cities", String(J.cities)], [T("国家", "Countries"), String(J.countries), "countries", String(J.countries)]);
    if (f.top_times >= 3) r.push([T("最常去", "Most often"), KL.place(J.lang, f.top.place, f.top.place_en).split(J.lang === "en" ? ", " : " · ")[0], "top"]);
    return r;
  }
  const list = [star, letter, credits, numbers, newyear], tools = { div, words, fit, reveal, ramp, ease, clamp, esc, seeded };
  const add = t => { if (!t || !t.id || typeof t.build !== "function") throw new Error("KP_ENDINGS.add: {id, build} are needed"); const i = list.findIndex(x => x.id === t.id); if (i >= 0) list[i] = t; else list.push(t); };
  function make(el, J, g) {
    const km = J.facts.km, man = km >= 10000 && J.lang !== "en", figures = stats(J);
    const d = { clauses: clauses(J.ending.text), stats: figures, rows: rows(J), km, kmText: km < 1000 ? "" : figures[1], kmNumber: man ? Math.round(km / 10000) : km >= 10000 ? Math.round(km / 10000) * 10000 : Math.round(km / 1000) * 1000,
      kmUnit: man ? KL.t(J.lang, "万公里", "") : KL.t(J.lang, "公里", "km"), newYear: J.facts.new_year, cities: J.cities, countries: J.countries, years: J.facts.years_text, lang: J.lang, brand: J.brand ? KL.t(J.lang, "用 KairoPhoto 制作", "Made with KairoPhoto") : "" };
    // one's own may fail: said in the preview (ending_picture() knows it by the magenta line); a film is not begun with one
    // that does, and were it to fail there, the star map stands in
    const wrong = e => { console.error("ending " + J.ending.template + ": " + (e && e.stack || e)); if (!J.preview) return null; el.innerHTML = ""; div(el, `left:0;right:0;top:0;border-top:${12 * g.u}px solid #ff00ff;padding:${50 * g.u}px;background:#fff;color:#c00;font-size:${34 * g.u}px;line-height:1.4;white-space:pre-wrap;overflow-wrap:anywhere`, esc(J.ending.template + ".js: " + (e && e.message || e))); return { place: { x: .5, y: .5, zoom: 1 }, draw() {} }; };
    const build = t => { el.innerHTML = ""; const at = Object.assign({ x: .5, y: .5, zoom: 1 }, t.place && t.place(g)), draw = t.build(el, d, g, tools); if (typeof draw !== "function") throw new Error("build() gives back no function"); return { place: at, draw }; };
    const plain = () => build(star), t = list.find(x => x.id === J.ending.template);
    if (!t) return wrong((window.KP_ENDING_ERRORS || []).join("\n") || "no such template") || plain();
    if (!t.own && [star, letter, credits, numbers, newyear].includes(t)) return build(t);
    let made;
    try { made = build(t); made.draw(-.5, []); made.draw(3, [[g.W / 2, g.H / 2]]); made.draw(7, [[g.W / 2, g.H / 2]]); } catch (e) { return wrong(e) || plain(); }
    return made;
  }
  return { list, add, make };
})();
