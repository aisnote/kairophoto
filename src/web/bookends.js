// bookends.js — how a journey film opens and closes: a globe that turns, and comes down onto the film's own map; at the end
// the map folds back into the globe, and the route becomes its rim. journey.html draws them before the film's first moment
// (t < 0) and after its last, over its own map: the picture where they meet is the film's, whatever is changed here.
//
// What they say and show is worked out in the program (bookends.cpp) and handed over as data; nothing is chosen here:
//   opening {style, seconds, tag, year, stats: [{n, unit, label}] | board: {before, after, levels: []}, cities: [{name, lat, lon}], big, small}
//   closing {style, seconds, tag, year, year_to, board: {before, after, levels: []}, line, loop, brand}
// A picture depends on its time alone: no clock, no chance. Nothing is fetched.
const KP_BOOKENDS = (() => {
  "use strict";
  const PI = Math.PI, RAD = PI / 180, TAU = 2 * PI;
  const clamp = (v, a = 0, b = 1) => Math.max(a, Math.min(b, v)), lerp = (a, b, k) => a + (b - a) * k, ramp = (t, a, d) => clamp((t - a) / d);
  const smooth = x => { x = clamp(x); return x * x * (3 - 2 * x); }, out3 = x => 1 - Math.pow(1 - x, 3), out4 = x => 1 - Math.pow(1 - x, 4), in3 = x => x * x * x;
  const io2 = x => x < .5 ? 2 * x * x : 1 - Math.pow(-2 * x + 2, 2) / 2, io3 = x => x < .5 ? 4 * x * x * x : 1 - Math.pow(-2 * x + 2, 3) / 2;
  const back = (x, c = 1.7) => x <= 0 ? 0 : x >= 1 ? 1 : 1 + (c + 1) * Math.pow(x - 1, 3) + c * Math.pow(x - 1, 2);
  const ioBack = (x, c = 1.15) => { c *= 1.525; x *= 2; return x < 1 ? x * x * ((c + 1) * x - c) / 2 : ((x -= 2) * x * ((c + 1) * x + c) + 2) / 2; };
  const seeded = s => () => (s = s * 16807 % 2147483647) / 2147483647;
  const wrap = a => a - TAU * Math.round(a / TAU);
  const GOLD = a => `rgba(255,207,92,${a})`, WHITE = a => `rgba(244,246,251,${a})`;
  const TEXT_GOLD = "linear-gradient(178deg,#fff6d6 12%,#ffd873 46%,#e09a2f 92%)";
  const el = (parent, css, html) => { const e = document.createElement("div"); e.style.cssText = css; if (html !== undefined) e.textContent = html; parent.appendChild(e); return e; };

  // ---------------------------------------------------------------- the land, cut into squares of 5 degrees: what lies
  // behind the globe is left out square by square, and the map unrolls without a polygon ever being torn
  let CELLS = null;
  function cells(WORLD) {
    if (CELLS) return CELLS;
    const M = WORLD.w, step = M / 72, over = .15, found = new Map();
    const half = (ring, axis, at, low) => {
      const o = [], keep = p => low ? p[axis] <= at : p[axis] >= at;
      for (let i = 0, n = ring.length; i < n; i++) {
        const a = ring[i], b = ring[(i + 1) % n], ka = keep(a), kb = keep(b);
        if (ka) o.push(a);
        if (ka !== kb) { const k = (at - a[axis]) / (b[axis] - a[axis]), p = [a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k]; p[axis] = at; o.push(p); }
      }
      return o;
    };
    const cut = (ring, x0, x1, y0, y1) => {
      if (ring.length < 3) return;
      let ax = Infinity, bx = -Infinity, ay = Infinity, by = -Infinity;
      for (const p of ring) { if (p[0] < ax) ax = p[0]; if (p[0] > bx) bx = p[0]; if (p[1] < ay) ay = p[1]; if (p[1] > by) by = p[1]; }
      const narrow = (lo, hi, a, b) => { while (hi - lo > 1) { const m = (lo + hi) >> 1; if (b <= m * step) hi = m; else if (a >= m * step) lo = m; else break; } return [lo, hi]; };
      [x0, x1] = narrow(x0, x1, ax, bx); [y0, y1] = narrow(y0, y1, ay, by);
      if (x1 - x0 <= 1 && y1 - y0 <= 1) { const key = x0 * 100 + y0; if (!found.has(key)) found.set(key, { x: x0, y: y0, rings: [] }); found.get(key).rings.push(ring); return; }
      if (x1 - x0 >= y1 - y0) { const m = (x0 + x1) >> 1; cut(half(ring, 0, m * step + over, true), x0, m, y0, y1); cut(half(ring, 0, m * step - over, false), m, x1, y0, y1); }
      else { const m = (y0 + y1) >> 1; cut(half(ring, 1, m * step + over, true), x0, x1, y0, m); cut(half(ring, 1, m * step - over, false), x0, x1, m, y1); }
    };
    for (const part of WORLD.land.split("M")) {
      if (!part) continue;
      const ring = part.replace("Z", "").split("L").map(p => p.split(" ").map(Number));
      if (ring.length > 2) cut(ring, 0, 72, 0, 72);
    }
    const lonlat = (x, y) => { const my = PI - y / M * TAU, la = Math.atan(Math.sinh(my)); return [x / M * TAU - PI, Math.sin(la), Math.cos(la), my]; };
    const pack = (ring, tol) => {
      const o = []; let lx = 1e9, ly = 1e9;
      ring.forEach((p, i) => { if (tol && i && i < ring.length - 1 && Math.abs(p[0] - lx) + Math.abs(p[1] - ly) < tol) return; lx = p[0]; ly = p[1]; o.push(...lonlat(p[0], p[1])); });
      return new Float64Array(o);
    };
    CELLS = [...found.values()].map(c => { const [lon, sp, cp, my] = lonlat((c.x + .5) * step, (c.y + .5) * step); return { lon, sp, cp, my, fine: c.rings.map(r => pack(r, 0)), rough: c.rings.map(r => pack(r, 1.2)) }; });
    return CELLS;
  }

  // ---------------------------------------------------------------- the globe that is also the map. z: 0 the globe, 1 the
  // film's view. Near (a region): it is flown down to. Far (half the world or more): the globe unrolls.
  function Globe(ctx, env) {
    const { W, H, u, M, WORLD } = env;
    const stars = (() => { const r = seeded(11), n = Math.round(150 * Math.sqrt(W * H / (1080 * 1920))); return Array.from({ length: n }, () => ({ x: r() * W, y: r() * H, r: (.8 + r() * 1.8) * u, f: 1 + Math.floor(r() * 4), p: r() * TAU })); })();
    // view: the film's [x, y, width] at the seam; at: the map point held on to (the route's middle)
    function seam(view, at) {
      const K = W / view[2], S = M * K / TAU;
      return { K, S, at, lon: wrap(at[0] / M * TAU - PI), lat: Math.atan(Math.sinh(PI - at[1] / M * TAU)), my: PI - at[1] / M * TAU,
               x: (at[0] - view[0]) * K + W / 2, y: (at[1] - view[1]) * K + H / 2 };
    }
    // st: {z, lon, lat (the globe's middle), cx, cy, R}
    function view(m, st) {
      const near = 1.5 * m.S > W * .55 + Math.abs(m.x - W / 2), z = st.z, c = clamp(z), e = smooth(c);
      const s = st.R * Math.pow(m.S / st.R, z), k = smooth((c - .42) / .42), tau = near ? st.lat * (1 - k) : st.lat * (1 - smooth(c / .42));
      const F = [lerp(st.cx, m.x, e), lerp(st.cy, m.y, e)], ct = Math.cos(tau), sn = Math.sin(tau);
      const v = { near, z, c, s, k, F, tau, lon: st.lon, tx: 0, ty: 0 };
      const at = (d, sp, cp, my) => {
        let X = cp * Math.sin(d), Zc = cp * Math.cos(d), Y = sp * ct - Zc * sn; const Z = sp * sn + Zc * ct;
        if (Z < 0) { if (k > 0 && !near) { X = (d < 0 ? -1 : 1) * cp; Y = sp; } else { const n = Math.hypot(X, Y) || 1; X /= n; Y /= n; } }
        return [v.tx + s * lerp(X, d, k), v.ty - s * lerp(Y, my, k), Z];
      };
      const mid = at(wrap(m.lon - st.lon), Math.sin(m.lat), Math.cos(m.lat), m.my), hold = near ? (k > 0 ? 1 : 0) : k;
      v.tx = F[0] - mid[0] * hold; v.ty = F[1] - mid[1] * hold;
      v.d = (d, sp, cp, my) => at(d, sp, cp, my);
      v.p = (lon, lat) => at(wrap(lon - st.lon), Math.sin(lat), Math.cos(lat), Math.log(Math.tan(PI / 4 + clamp(lat, -1.48, 1.48) / 2)));
      v.glow = near ? clamp(1 - c * 2.2) : clamp(1 - k * 3) * clamp(1 - c * 1.2);
      // the film's own map takes over where the globe has become flat: the same picture, with lakes, borders and light
      v.film = clamp((c - .85) / .13);
      const kk = s * TAU / M; v.map = [m.at[0] - (F[0] - W / 2) / kk, m.at[1] - (F[1] - H / 2) / kk, W / kk];
      return v;
    }
    function rim(v) {
      ctx.beginPath();
      if (v.k <= 0) { ctx.arc(v.tx, v.ty, v.s, 0, TAU); return; }
      if (v.near) for (let i = 0; i <= 120; i++) {
        const a = i / 120 * TAU, X = Math.cos(a), Y = Math.sin(a), ct = Math.cos(v.tau), sn = Math.sin(v.tau), sp = clamp(Y * ct, -.996, .996), d = Math.atan2(X, -Y * sn);
        const q = [v.tx + v.s * lerp(X, d, v.k), v.ty - v.s * lerp(Y, Math.atanh(sp), v.k)]; i ? ctx.lineTo(q[0], q[1]) : ctx.moveTo(q[0], q[1]);
      } else for (let i = 0; i <= 120; i++) {
        const side = i <= 60 ? 1 : -1, j = i <= 60 ? i : 120 - i, la = lerp(-84, 84, j / 60) * RAD, q = v.d(side * (PI - 1e-6), Math.sin(la), Math.cos(la), Math.atanh(Math.sin(la)));
        i ? ctx.lineTo(q[0], q[1]) : ctx.moveTo(q[0], q[1]);
      }
      ctx.closePath();
    }
    function draw(v, t) {
      const c = ctx, { s, k, c: zc, F, glow } = v;
      c.setTransform(1, 0, 0, 1, 0, 0); c.globalAlpha = 1; c.shadowBlur = 0; c.setLineDash([]); c.clearRect(0, 0, W, H);
      c.canvas.style.opacity = 1 - v.film;                     // the globe fades as one picture over the film's map
      if (v.film >= 1) return;
      c.fillStyle = "#060b14"; c.fillRect(0, 0, W, H);
      const far = smooth((zc - .5) / .35); if (far > 0) { c.fillStyle = `rgba(10,17,29,${far})`; c.fillRect(0, 0, W, H); }
      // the stars, drawn out into streaks by the flight
      const sa = clamp(1 - zc * 1.5);
      if (sa > 0) for (const o of stars) {
        const m = 1 + zc * zc * 9, m0 = 1 + Math.pow(Math.max(0, zc - .05), 2) * 9;
        c.strokeStyle = `rgba(214,226,255,${sa * (.45 + .4 * Math.sin(t * o.f + o.p))})`; c.lineWidth = o.r * 2; c.lineCap = "round"; c.beginPath();
        c.moveTo(F[0] + (o.x - F[0]) * m0, F[1] + (o.y - F[1]) * m0); c.lineTo(F[0] + (o.x - F[0]) * m + .01, F[1] + (o.y - F[1]) * m); c.stroke();
      }
      if (glow > 0) { const g = c.createRadialGradient(F[0], F[1], s * .96, F[0], F[1], s * 1.32); g.addColorStop(0, `rgba(86,140,235,${.42 * glow})`); g.addColorStop(.35, `rgba(86,140,235,${.12 * glow})`); g.addColorStop(1, "rgba(86,140,235,0)"); c.fillStyle = g; c.fillRect(0, 0, W, H); }
      rim(v); c.fillStyle = "#0a111d"; c.fill();
      if (glow > 0) { const g = c.createRadialGradient(F[0] - s * .38, F[1] - s * .45, s * .05, F[0], F[1], s); g.addColorStop(0, "#223a66"); g.addColorStop(.6, "#111d33"); g.addColorStop(1, "#0a111d"); c.globalAlpha = glow; c.fillStyle = g; c.fill(); c.globalAlpha = 1; }
      // the net of latitudes and longitudes
      const net = .13 * (1 - k) * clamp(1 - zc * 1.4);
      if (net > .004) {
        c.beginPath();
        const line = f => { let on = false; for (let i = 0; i <= 36; i++) { const q = f(i / 36); if (q[2] < 0) { on = false; continue; } on ? c.lineTo(q[0], q[1]) : c.moveTo(q[0], q[1]); on = true; } };
        for (let a = -160; a <= 180; a += 20) line(f => v.p(a * RAD, lerp(-80, 80, f) * RAD));
        for (let a = -80; a <= 80; a += 20) { line(f => v.p(lerp(-180, 0, f) * RAD, a * RAD)); line(f => v.p(lerp(0, 180, f) * RAD, a * RAD)); }
        c.strokeStyle = `rgba(140,175,235,${net})`; c.lineWidth = 1.5 * u; c.stroke();
      }
      // the land
      c.beginPath();
      const ct = Math.cos(v.tau), sn = Math.sin(v.tau), rough = s < 560 * u, edge = 60 * u, size = s * .13;
      for (const q of cells(WORLD)) {
        const d = wrap(q.lon - v.lon), Z = q.sp * sn + q.cp * Math.cos(d) * ct;
        if (Z < -.13 && (k <= 0 || v.near)) continue;
        if (!rough) { const m = v.d(d, q.sp, q.cp, q.my); if (m[0] < -size - edge || m[0] > W + size + edge || m[1] < -size * 2 - edge || m[1] > H + size * 2 + edge) continue; }
        const shift = d - q.lon;
        for (const r of rough ? q.rough : q.fine) { for (let i = 0; i < r.length; i += 4) { const o = v.d(r[i] + shift, r[i + 1], r[i + 2], r[i + 3]); i ? c.lineTo(o[0], o[1]) : c.moveTo(o[0], o[1]); } c.closePath(); }
      }
      const mix = (a, b) => Math.round(lerp(a, b, zc)); c.fillStyle = `rgb(${mix(50, 31)},${mix(74, 46)},${mix(116, 69)})`; c.fill();
      if (glow > 0) {
        c.save(); rim(v); c.clip();
        const g = c.createRadialGradient(F[0] - s * .45, F[1] - s * .5, s * .5, F[0] - s * .2, F[1] - s * .2, s * 1.5); g.addColorStop(0, "rgba(3,6,12,0)"); g.addColorStop(1, `rgba(3,6,12,${.8 * glow})`); c.fillStyle = g; c.fillRect(0, 0, W, H); c.restore();
        rim(v); c.strokeStyle = `rgba(255,214,120,${.7 * glow})`; c.lineWidth = 2.5 * u; c.shadowColor = "#ffc94d"; c.shadowBlur = 34 * u; c.stroke(); c.shadowBlur = 0;
      }
      c.globalAlpha = 1;
    }
    // the way from one place to another over the globe, a little above it. a, b: [lon, lat]; q: how much of it
    function arc(v, a, b, q, alpha) {
      if (q <= 0 || alpha <= 0) return;
      const vec = p => [Math.cos(p[1]) * Math.cos(p[0]), Math.cos(p[1]) * Math.sin(p[0]), Math.sin(p[1])], A = vec(a), B = vec(b), w = Math.acos(clamp(A[0] * B[0] + A[1] * B[1] + A[2] * B[2], -1, 1));
      if (w < 1e-4) return;
      const lift = .13 * Math.min(1, w / .7), c = ctx, n = Math.ceil(clamp(w * 50, 8, 90) * q) + 1;
      const at = f => { const x = Math.sin((1 - f) * w) / Math.sin(w), y = Math.sin(f * w) / Math.sin(w), p = [0, 1, 2].map(i => A[i] * x + B[i] * y), o = v.p(Math.atan2(p[1], p[0]), Math.asin(clamp(p[2], -1, 1))), h = 1 + lift * Math.sin(PI * f) * (1 - v.k); return [v.tx + (o[0] - v.tx) * h, v.ty + (o[1] - v.ty) * h, o[2]]; };
      c.lineCap = "round"; c.lineJoin = "round"; c.shadowColor = "#ffc94d";
      for (const [wd, al, bl] of [[11, .16, 22], [4, .95, 10]]) {
        c.beginPath(); let on = false;
        for (let i = 0; i <= n; i++) { const o = at(q * i / n); if (o[2] < .03) { on = false; continue; } on ? c.lineTo(o[0], o[1]) : c.moveTo(o[0], o[1]); on = true; }
        c.strokeStyle = GOLD(al * alpha); c.lineWidth = wd * u; c.shadowBlur = bl * u; c.stroke();
      }
      const e = at(q); if (q < 1 && e[2] > .03) { c.fillStyle = `rgba(255,250,230,${alpha})`; c.shadowBlur = 30 * u; c.beginPath(); c.arc(e[0], e[1], 9 * u, 0, TAU); c.fill(); }
      c.shadowBlur = 0;
    }
    // a place on it: since: seconds ago it was reached
    function place(v, lon, lat, since, alpha, name, again) {
      if (since < 0 || alpha <= 0) return;
      const o = v.p(lon, lat), c = ctx; if (o[2] < .03) return;
      const pop = clamp(since / .25), ph = again ? (since % 1.4) / 1.4 : pop, b = 1 + 1.6 * (1 - pop) * (1 - pop);
      c.fillStyle = GOLD(alpha); c.beginPath(); c.arc(o[0], o[1], 8 * u * b, 0, TAU); c.fill();
      c.strokeStyle = GOLD(alpha * (1 - ph) * .9); c.lineWidth = 3 * u; c.beginPath(); c.arc(o[0], o[1], (8 + 46 * ph) * u, 0, TAU); c.stroke();
      if (name) { c.font = `700 ${36 * u}px ${env.font}`; c.textBaseline = "middle"; c.lineJoin = "round"; const left = o[0] + c.measureText(name).width + 40 * u > W, x = left ? o[0] - 20 * u : o[0] + 20 * u; c.textAlign = left ? "right" : "left";
        c.lineWidth = 8 * u; c.strokeStyle = `rgba(6,11,20,${.85 * alpha * pop})`; c.strokeText(name, x, o[1] - 26 * u); c.fillStyle = WHITE(alpha * pop); c.fillText(name, x, o[1] - 26 * u); c.textAlign = "left"; }
    }
    return { seam, view, draw, arc, place };
  }

  // ---------------------------------------------------------------- where things stand, by the film's shape (at 1080 px)
  const LAYOUT = {
    open: {
      tall: { x: 0, w: 1080, mid: true, tag: [140, 46], year: [212, 330], row: [566, 196], globe: [540, 1262, 430], big: [1236, 94], small: [1384, 60], away: .84 },
      square: { x: 0, w: 1080, mid: true, tag: [44, 32], year: [84, 176], row: [284, 104], globe: [540, 738, 312], big: [760, 66], small: [862, 42], away: .88 },
      wide: { x: 110, w: 780, mid: false, tag: [236, 42], year: [298, 270], row: [596, 168], globe: [1380, 540, 410], big: [800, 72], small: [906, 44], away: 1 } },
    close: {
      tall: { x: 0, w: 1080, mid: true, tag: [140, 46], year: [212, 330], row: [566, 196], globe: [540, 1036, 420], line: [1510, 78, 250], board: { scale: .86, globe: [540, 1088, 385], line: [1528, 76, 250] } },
      square: { x: 0, w: 1080, mid: true, tag: [36, 30], year: [70, 150], row: [242, 88], globe: [540, 552, 290], line: [880, 48, 132], board: { scale: .96, globe: [540, 604, 256], line: [884, 46, 132] } },
      wide: { x: 110, w: 780, mid: false, tag: [236, 42], year: [298, 270], row: [596, 150], globe: [1380, 540, 410], line: [640, 64, 300], board: { scale: 1, globe: [1380, 540, 410], line: [800, 56, 200] } } } };
  const shape = g => g.tall ? "tall" : g.wide ? "wide" : "square";

  // the tag, the year and, below them, the board or the figures
  function Title(parent, spec, lay, g) {
    const { u } = g, box = el(parent, `position:absolute;left:${lay.x * u}px;top:0;width:${lay.w * u}px;height:0;transform-origin:${lay.mid ? "50%" : "0"} 0`), just = lay.mid ? "center" : "flex-start";
    const bar = d => `display:block;width:${96 * u}px;height:${3 * u}px;background:linear-gradient(${d}deg,rgba(255,201,77,0),#ffc94d)`;
    const cjk = g.lang !== "en", space = cjk ? .42 : .2;
    const tag = el(box, `position:absolute;top:${lay.tag[0] * u}px;left:0;width:100%;display:flex;justify-content:${just};align-items:center;gap:${26 * u}px;color:#ffc94d;font-size:${lay.tag[1] * u}px;font-weight:700;white-space:nowrap;line-height:1.3`);
    const b0 = lay.mid ? el(tag, bar(90)) : null, word = el(tag, "", spec.tag || ""), b1 = el(tag, bar(270));
    if (!spec.tag) tag.style.display = "none";
    const year = el(box, `position:absolute;top:${lay.year[0] * u}px;left:0;width:100%;text-align:${lay.mid ? "center" : "left"};font-family:Anton,sans-serif;font-size:${lay.year[1] * u}px;line-height:1.02;white-space:nowrap`);
    const from = [...(spec.year || "")], to = [...(spec.year_to || spec.year || "")], rolls = from.length === to.length;
    const digits = (rolls ? from : to).map((ch, i) => {
      const slot = document.createElement("span"); slot.style.cssText = `display:inline-block;overflow:hidden;vertical-align:top;height:1.06em;padding:0 ${5 * u}px`; year.appendChild(slot);
      const reel = document.createElement("span"); reel.style.cssText = "display:block"; slot.appendChild(reel);
      const face = x => { const f = document.createElement("span"); f.textContent = x; f.style.cssText = `display:block;height:1.06em;background:linear-gradient(105deg,rgba(255,255,255,0) 42%,rgba(255,255,255,.95) 50%,rgba(255,255,255,0) 58%) no-repeat,${TEXT_GOLD};background-size:300% 100%,100% 100%;-webkit-background-clip:text;background-clip:text;color:transparent`; reel.appendChild(f); return f; };
      const faces = [face(ch)]; if (rolls && to[i] !== ch) faces.push(face(to[i]));
      return { reel, faces };
    });
    // as large as there is room: "2026", or "2009–2027"
    let fs = lay.year[1] * u; const room = (lay.w - (lay.mid ? 120 : 0)) * u;
    for (let i = 0; i < 40; i++) { const w = [...year.children].reduce((s, e) => s + e.offsetWidth, 0); if (w <= room) break; fs *= Math.max(.8, room / w * .995); year.style.fontSize = fs + "px"; }
    year.style.top = (lay.year[0] + (lay.year[1] - fs / u) * .62) * u + "px";

    const row = el(box, `position:absolute;top:${lay.row[0] * u}px;left:0;width:100%;height:${lay.row[1] * 1.09 * u}px`);
    const tileCss = (w, h) => `position:absolute;top:0;width:${w}px;height:${h}px;border-radius:${h * .085}px;background:linear-gradient(180deg,#1d2d4b,#121d33);border:${Math.max(1, 2 * u)}px solid rgba(255,255,255,.1);box-shadow:0 ${h * .065}px ${h * .16}px rgba(0,0,0,.5);box-sizing:border-box;transform-origin:50% 0;backface-visibility:hidden`;
    const slit = (e, h) => el(e, `position:absolute;left:0;right:0;top:50%;height:${Math.max(1, h * .014)}px;background:rgba(4,8,16,.75)`);
    const parts = spec.board ? board(spec.board) : spec.stats && spec.stats.length ? stats(spec.stats) : { draw() {}, height: 0 };

    // the board that turns over like an airport's: one tile for each character, or for a word of a Latin name
    function board(b) {
      const split = s => !s ? [] : /^[　-ヿ㐀-鿿＀-￯]{1,7}$/.test(s) ? [...s] : [s];
      const all = { before: split(b.before), after: split(b.after), levels: b.levels.map(split) }, big = el(row, "position:absolute;visibility:hidden;white-space:nowrap;font-weight:900;font-size:100px;line-height:1");
      const wide = s => { if ([...s].length === 1 && !/[ -~]/.test(s)) return 1; big.textContent = s; return Math.max(1, big.offsetWidth / 100 * .70 + .46); };
      const gap = .092, across = ts => ts.reduce((s, x) => s + wide(x) + gap, 0), widest = Math.max(...all.levels.map(l => across([...all.before, ...l, ...all.after]) - gap));
      const S = Math.min(lay.row[1] * u, (lay.w - (lay.mid ? 110 : 0)) * u / widest), h = S * 1.09, top = (lay.row[1] * 1.09 * u - h) * .35;
      const tile = (s, gold) => { const w = wide(s) * S, e = el(row, tileCss(w, h)); e.style.top = top + "px"; el(e, `position:absolute;inset:0;display:flex;align-items:center;justify-content:center;font-weight:900;line-height:1;white-space:nowrap;font-size:${([...s].length === 1 && !/[ -~]/.test(s) ? .765 : .70) * S}px;${gold ? "color:#ffc94d" : ""}`, s); slit(e, h);
        const light = gold ? el(e, `position:absolute;inset:${-2 * u}px;border-radius:${h * .085}px;border:${3 * u}px solid #ffc94d;box-shadow:0 0 ${44 * u}px rgba(255,201,77,.5),inset 0 0 ${30 * u}px rgba(255,201,77,.18)`) : null; return { e, w, light }; };
      const gold = i => b.gold === "all" || i === all.levels.length - 1;
      const A = all.before.map(s => tile(s)), Z = all.after.map(s => tile(s)), L = all.levels.map((l, i) => l.map(s => tile(s, all.levels.length > 1 && gold(i))));
      const places = L.map(l => { const ts = [...A, ...l, ...Z], total = ts.reduce((s, x) => s + x.w + gap * S, -gap * S); let x = lay.mid ? (lay.w * u - total) / 2 : 0; return ts.map(q => { const at = x; x += q.w + gap * S; return at; }); });
      big.remove();
      // in: when it comes; turns: when it turns to each of the next levels
      return { height: top + h, draw(s, at, turns) {
        let lv = 0; turns.forEach((t, i) => { if (i < L.length - 1 && s >= t + .05) lv = i + 1; });
        const since = lv ? s - turns[lv - 1] : 9, slide = lv ? out3(clamp((since - .02) / .26)) : 1, pos = (i, j) => { const p = places[i]; return p[j]; };
        const put = (q, x, n, flip) => { const a = ramp(s, at + n * .06, .5), r = -95 * (1 - back(a, 1.8)) + flip; q.e.style.display = s < at + n * .06 ? "none" : "block"; q.e.style.opacity = clamp(a * 2.4); q.e.style.left = x + "px"; q.e.style.transform = `perspective(${3.6 * h}px) rotateX(${r}deg)`; };
        A.forEach((q, i) => put(q, lerp(pos(Math.max(0, lv - 1), i), pos(lv, i), slide), i, 0));
        Z.forEach((q, i) => { const j0 = A.length + L[Math.max(0, lv - 1)].length + i, j1 = A.length + L[lv].length + i; put(q, lerp(pos(Math.max(0, lv - 1), j0), pos(lv, j1), slide), j1, 0); });
        L.forEach((l, i) => l.forEach((q, j) => {
          const next = turns[i], go = i < L.length - 1 && next !== undefined ? clamp((s - next - j * .035) / .05) : 0, come = i ? clamp((s - turns[i - 1] - .05 - j * .035) / .24) : 1;
          if (i > lv || go >= 1 || come <= 0) { q.e.style.display = "none"; return; }
          put(q, pos(i, A.length + j), i ? 0 : A.length + j, go > 0 ? -88 * go : i ? 88 * (1 - back(come, 2.4)) : 0);
          if (q.light) { const on = i ? s - turns[i - 1] - .1 : s - at - .5; q.light.style.opacity = clamp(on / .12) * lerp(1, .58, clamp((on - .25) / .6)); }
        }));
      } };
    }
    // the figures, counting up
    function stats(list) {
      const n = list.length, gap = 18 * u, h = lay.row[1] * 1.09 * u, w = Math.min(320 * u, ((lay.w - (lay.mid ? 110 : 0)) * u - gap * (n - 1)) / n), total = n * w + (n - 1) * gap, x0 = lay.mid ? (lay.w * u - total) / 2 : 0;
      const text = (q, v) => q.n >= 1000 ? String(v).replace(/\B(?=(\d{3})+(?!\d))/g, ",") : String(v);
      const made = list.map((q, i) => {
        const e = el(row, tileCss(w, h)); e.style.left = x0 + i * (w + gap) + "px";
        const num = el(e, `position:absolute;left:0;right:0;top:${h * .1}px;text-align:center;font-family:Anton,sans-serif;font-size:${h * .47}px;line-height:1.1;color:#ffc94d;white-space:nowrap`), v = document.createElement("span"), un = document.createElement("span");
        v.textContent = text(q, q.n); un.textContent = q.unit || ""; un.style.cssText = `font-family:${g.font};font-weight:700;font-size:.42em;margin-left:.2em`; num.append(v, un);
        const lab = el(e, `position:absolute;left:0;right:0;bottom:${h * .11}px;text-align:center;font-size:${h * .165}px;font-weight:700;line-height:1.2;white-space:nowrap`, q.label);
        for (const [t, most] of [[num, h * .47], [lab, h * .165]]) { t.style.width = "max-content"; const k = Math.min(1, (w - 48 * u) / t.offsetWidth); t.style.width = ""; t.style.fontSize = most * k + "px"; if (t === num) t.style.top = h * .1 + most * (1 - k) * .55 + "px"; }
        return { e, v, q };
      });
      return { height: h, draw(s, at) { made.forEach((m, i) => { const a = ramp(s, at + i * .09, .5); m.e.style.display = a > 0 ? "block" : "none"; m.e.style.opacity = clamp(a * 2.4); m.e.style.transform = `perspective(${3.6 * h}px) rotateX(${-95 * (1 - back(a, 1.8))}deg)`; m.v.textContent = text(m.q, Math.round(m.q.n * out3(ramp(s, at + .15 + i * .09, 1.5)))); }); } };
    }
    return { box, bottom: () => (lay.row[0] * u + parts.height),
      // s: the time; o: {from, row, turns, roll, scale, shift, skew, alpha}
      draw(s, o) {
        box.style.display = o.alpha > 0 && s >= o.from - .2 ? "block" : "none"; box.style.opacity = o.alpha;
        box.style.transform = `translate(${(o.dx || 0) * u}px,${(o.shift || 0) * u}px) scale(${o.scale}) skewX(${o.skew || 0}deg)`;
        const a = out3(ramp(s, o.from, .7)); tag.style.opacity = lerp(o.dim || 0, 1, ramp(s, o.from, .3)); word.style.letterSpacing = lerp(space * 2.2, space, a) + "em"; word.style.marginRight = -lerp(space * 2.2, space, a) + "em";
        const bw = out3(ramp(s, o.from + .15, .5)); if (b0) b0.style.transform = `scaleX(${bw})`; b1.style.transform = `scaleX(${bw})`;
        digits.forEach((d, i) => {
          const p = out4(ramp(s, o.from + .03 + i * .055 * Math.min(1, 4 / digits.length), .5)), r = d.faces.length > 1 && o.roll !== undefined ? back(ramp(s, o.roll, .5), 1.6) : 0;
          d.reel.style.transform = `translateY(${lerp(105, 0, p) * 1.06 / 100 - r * 1.06}em) skewY(${8 * (1 - p)}deg)`;
          const sh = 130 - 160 * io2(ramp(s, o.from + .45 + i * .05, .7)); d.faces.forEach(f => { f.style.backgroundPosition = `${sh}% 0,0 0`; });
        });
        parts.draw(s, o.row, o.turns || []);
      } };
  }

  // a line of text that comes up from below its own edge
  function Rise(parent, css, text) {
    const e = el(parent, "position:absolute;overflow:hidden;white-space:nowrap;" + css), i = document.createElement("span"); i.style.cssText = "display:inline-block"; i.textContent = text; e.appendChild(i);
    return { e, i, draw(s, at, alpha) { const p = out4(ramp(s, at, .42)); e.style.display = p > 0 && alpha > 0 ? "block" : "none"; i.style.transform = `translateY(${110 * (1 - p)}%)`; e.style.opacity = alpha; } };
  }
  const fitWidth = (r, size, room) => { r.e.style.fontSize = size + "px"; const w = r.i.offsetWidth; if (w > room) r.e.style.fontSize = size * room / w + "px"; };

  // the film's route on the screen: every leg the arc that journey.html draws; where each stop is among the points
  function route(pts) {
    const o = [pts[0]], at = [0];
    for (let i = 1; i < pts.length; i++) {
      const a = pts[i - 1], b = pts[i], dx = b[0] - a[0], dy = b[1] - a[1], len = Math.hypot(dx, dy) || 1; let nx = dy / len, ny = -dx / len; if (ny > 0) { nx = -nx; ny = -ny; }
      const q = [(a[0] + b[0]) / 2 + nx * len * .2, (a[1] + b[1]) / 2 + ny * len * .2], n = pts.length > 60 ? 8 : 24;
      for (let j = 1; j <= n; j++) { const f = j / n, w = 1 - f; o.push([w * w * a[0] + 2 * w * f * q[0] + f * f * b[0], w * w * a[1] + 2 * w * f * q[1] + f * f * b[1]]); }
      at.push(o.length - 1);
    }
    return { pts: o, at };
  }
  const bounds = pts => pts.reduce((b, p) => [Math.min(b[0], p[0]), Math.min(b[1], p[1]), Math.max(b[2], p[0]), Math.max(b[3], p[1])], [Infinity, Infinity, -Infinity, -Infinity]);

  const layer = (parent, W, H) => { const e = document.createElement("canvas"); e.width = W; e.height = H; e.style.cssText = "position:absolute;left:0;top:0"; parent.appendChild(e); return e.getContext("2d"); };
  // g: {W, H, u, tall, wide, lang, font, M, WORLD}; stops: [[x, y] on the map]; view: the film's view where they meet
  function opening(parent, spec, g, stops, view) {
    const { W, H, u } = g, lay = LAYOUT.open[shape(g)], under = layer(parent, W, H), c = layer(parent, W, H), globe = Globe(under, g), bx = bounds(stops), mid = [(bx[0] + bx[2]) / 2, (bx[1] + bx[3]) / 2], m = globe.seam(view, mid), twist = !!spec.board;
    const on = stops.map(p => [(p[0] - view[0]) * m.K + W / 2, (p[1] - view[1]) * m.K + H / 2]), way = route(on), b = bounds(way.pts), ll = stops.map(p => [wrap(p[0] / g.M * TAU - PI), Math.atan(Math.sinh(PI - p[1] / g.M * TAU))]);
    const shade = el(parent, `position:absolute;left:0;top:0;width:${W}px;height:${H}px;opacity:0`), title = Title(parent, spec, lay, g);
    // the words at the landing: below the route; where it fills the picture, at the foot, on a darker ground, and the title goes
    const pad = 46 * u, ring = Math.max(g.tall ? 176 * u : 130 * u, Math.hypot(b[2] - b[0], b[3] - b[1]) / 2 + 34 * u), cxy = [(b[0] + b[2]) / 2, (b[1] + b[3]) / 2];
    const left = !lay.mid, clearTitle = left ? b[0] > (lay.x + lay.w * .86) * u + pad : b[1] > title.bottom() * lay.away + pad, high = (lay.small[0] - lay.big[0] + lay.small[1] * 1.5) * u;
    let top = lay.big[0] * u, foot = false, center = lay.mid;
    if (left ? !clearTitle : b[3] + pad > top) { if (!left && b[3] + pad + high < H - 190 * u) top = b[3] + pad; else { foot = true; top = H - high - (g.tall ? 170 : 64) * u; } if (left) center = true; }
    const callout = ring < (g.tall ? 300 : 230) * u && !foot && cxy[1] + ring < top + (left ? 1e9 : -6 * u), stem = callout && !left ? Math.min(76 * u, top - (cxy[1] + ring) - 18 * u) : 0;
    if (foot) shade.style.background = `linear-gradient(180deg,rgba(8,13,24,0) ${Math.round((top / H) * 100) - 16}%,rgba(8,13,24,.9) ${Math.round((top / H) * 100) + 1}%,rgba(8,13,24,.95) 100%)`;
    const box = center ? `left:0;width:${W}px;text-align:center` : `left:${lay.x * u}px;width:${lay.w * u}px;text-align:left`, glowing = "text-shadow:0 2px 20px rgba(4,8,16,.9)";
    const big = Rise(parent, `${box};top:${top}px;font-weight:900;line-height:1.32;${glowing}`, spec.big || ""), small = Rise(parent, `${box};top:${top + (lay.small[0] - lay.big[0]) * u}px;font-weight:700;line-height:1.4;color:#ffc94d;${glowing}`, spec.small || "");
    const room = (center ? W - 130 * u : lay.w * u); fitWidth(big, lay.big[1] * u, room); fitWidth(small, lay.small[1] * u, room);

    // the turn: from a quarter past, eastwards, once round; it slows down where the film begins
    const near = globe.view(m, { z: 0, lon: 0, lat: 0, cx: 0, cy: 0, R: 1 }).near, START = 100 * RAD, T = { spin: .3, brake: 2.15, rest: 2.75, dive: 3.05, land: 4.5 };
    const turned = s => { if (s < T.spin) return START * (1 + .05 * (s / T.spin - 1)); if (s < T.brake) { const f = (s - T.spin) / (T.brake - T.spin); return lerp(START, TAU - 32 * RAD, .18 * f + .82 * f * f); } return lerp(TAU - 32 * RAD, TAU, back(ramp(s, T.brake, T.rest - T.brake), 1.5)); };
    const when = a => { let lo = T.spin, hi = T.brake; for (let i = 0; i < 30; i++) { const q = (lo + hi) / 2; turned(q) < a ? lo = q : hi = q; } return hi; };
    // what is flown on it: the cities one dreams of, as the globe shows them; or the film's own way, as it comes into sight
    const dream = (spec.cities || []).map(q => { const lon = q.lon * RAD; let a = wrap(lon - m.lon); if (a <= 0) a += TAU; return { name: q.name, p: [lon, q.lat * RAD], a }; }).filter(q => q.a > START * 1.02 && q.a < TAU - 40 * RAD).sort((a, b) => a.a - b.a);
    dream.forEach(q => { q.t = Math.max(.42, when(q.a - 26 * RAD)); }); if (dream.length) dream.push({ name: "", p: [m.lon, m.lat], t: 2.6 });
    const spread = Math.max(bx[2] - bx[0], bx[3] - bx[1]) / g.M * 360, real = !dream.length && spread > 6;
    const turns = (spec.board ? spec.board.levels.slice(1) : []).map((_, i, all) => all.length > 1 ? [2.72, 3.16][i] : 2.86);

    return { draw(s) {
      const rise = .42 * (1 - out3(ramp(s, 0, .7))), z = near ? ioBack(ramp(s, T.dive, T.land - T.dive), twist ? 1.15 : .8) : io3(ramp(s, T.dive - .05, T.land - T.dive));
      const R = lay.globe[2] * u * (1 - .22 * rise), st = { z, lon: m.lon + turned(s), lat: lerp(12 * RAD, clamp(m.lat, -50 * RAD, 50 * RAD), io2(ramp(s, 1.7, 1.05))), cx: lay.globe[0] * u, cy: lay.globe[1] * u + rise * (g.tall ? 760 : 420) * u, R };
      if (near) st.lat = lerp(12 * RAD, m.lat, io2(ramp(s, 1.7, 1.05)));
      const v = globe.view(m, st); globe.draw(v, s); c.clearRect(0, 0, W, H);
      const gone = clamp(1 - ramp(s, 2.85, .4)) * clamp(1 - v.c * 2);
      if (dream.length) { for (let i = 1; i < dream.length; i++) { const a = dream[i - 1], d = dream[i]; globe.arc(v, a.p, d.p, ramp(s, a.t, d.t - a.t), gone); } dream.forEach(q => globe.place(v, q.p[0], q.p[1], s - q.t, gone, q.name)); }
      else {
        const on = clamp(1 - Math.max(0, v.c - .3) * 4);
        if (real) { const f = ramp(s, 1.35, 1.6) * (ll.length - 1); for (let i = 1; i < ll.length; i++) globe.arc(v, ll[i - 1], ll[i], clamp(f - i + 1), on * clamp(1.25 - ll.length / 120, .35, 1)); if (ll.length <= 40) ll.forEach((p, i) => globe.place(v, p[0], p[1], f >= i ? (f - i) / (ll.length - 1) * 1.6 + (i ? 0 : s - 1.35) : -1, on, "")); }
        else globe.place(v, m.lon, m.lat, s - 2.2, on, "", true);
      }
      // the landing
      const fade = 1 - in3(ramp(s, 5.72, .3)), rg = ramp(s, 4.3, .8);
      if (rg > 0 && rg < 1 && near) { const e = out3(rg); for (const [o, wd] of [[0, 7], [.16, 3]]) { c.strokeStyle = GOLD((1 - rg) * .9); c.lineWidth = (wd * (1 - rg) + 1) * u; c.beginPath(); c.arc(cxy[0], cxy[1], Math.max(0, e - o) * 640 * u, 0, TAU); c.stroke(); } }
      const q = io2(ramp(s, 4.48, .62)), a = ramp(s, 4.45, .1) * fade;
      if (a > 0) {
        if (callout) { const k = out3(ramp(s, 4.55, .5)); c.save(); c.translate(cxy[0], cxy[1]); c.rotate(s * .5); c.setLineDash([16 * u, 14 * u]); c.strokeStyle = GOLD(.75 * a); c.lineWidth = 3 * u; c.beginPath(); c.arc(0, 0, ring, 0, TAU * k); c.stroke(); c.restore(); c.setLineDash([]);
          const e = clamp(k * 2 - 1); if (e > 0 && stem > 8 * u) { c.beginPath(); c.moveTo(cxy[0], cxy[1] + ring); c.lineTo(cxy[0], cxy[1] + ring + stem * e); c.strokeStyle = GOLD(.75 * a); c.lineWidth = 3 * u; c.stroke(); } }
        const n = Math.floor((way.pts.length - 1) * q); c.lineCap = "round"; c.lineJoin = "round";
        for (const [wd, al, bl] of [[12, .2, 26], [5, 1, 12]]) { c.beginPath(); c.moveTo(way.pts[0][0], way.pts[0][1]); for (let i = 1; i <= n; i++) c.lineTo(way.pts[i][0], way.pts[i][1]); c.strokeStyle = GOLD(al * a); c.lineWidth = wd * u; c.shadowColor = "#ffc94d"; c.shadowBlur = bl * u; c.stroke(); } c.shadowBlur = 0;
        on.forEach((p, i) => { if (way.at[i] > n) return; const end = i === 0 || i === on.length - 1; c.fillStyle = i && i === on.length - 1 ? `rgba(255,122,104,${a})` : `rgba(255,255,255,${a})`; c.beginPath(); c.arc(p[0], p[1], (end ? 8 : 5.5) * u, 0, TAU); c.fill(); });
        if (q > 0 && q < 1) { const p = way.pts[n]; c.fillStyle = `rgba(255,250,230,${a})`; c.shadowColor = "#ffc94d"; c.shadowBlur = 24 * u; c.beginPath(); c.arc(p[0], p[1], 8 * u, 0, TAU); c.fill(); c.shadowBlur = 0; }
      }
      const jolt = twist ? (s < 2.66 ? out3(ramp(s, 2.52, .14)) : Math.exp(-(s - 2.66) * 7) * Math.cos((s - 2.66) * 17)) : 0, away = io2(ramp(s, 3.15, 1.2));
      title.draw(s, { from: .05, dim: .85, row: .26, turns, scale: lerp(1, lay.away, away), shift: -34 * away * (g.tall ? 1 : .2), skew: -4 * jolt, dx: (lay.mid ? 18 : -10) * jolt, alpha: fade * (clearTitle ? 1 : 1 - ramp(s, 3.75, .45)) });
      shade.style.opacity = foot ? ramp(s, 4.35, .35) * fade : 0;
      big.draw(s, 4.62, fade); small.draw(s, 4.86, fade);
      return { film: v.film, map: v.map };
    } };
  }

  // the line, in the parts it is said in; [..] is the word it turns on
  function Line(parent, css, text, size, w, h, lang) {
    const box = el(parent, "position:absolute;" + css), parts = text.split("\n").flatMap((l, i, all) => l.split(/(?<=[，。；：、！？])|(?<=[,;:.!?]) /).map(x => x.trim()).filter(Boolean).concat(i < all.length - 1 ? ["\n"] : []));
    const made = parts.map((p, i) => {
      if (p === "\n") { box.appendChild(document.createElement("br")); return null; }
      const o = document.createElement("span"), n = document.createElement("span"); o.style.cssText = "display:inline-block;overflow:hidden;vertical-align:top"; n.style.cssText = "display:inline-block"; o.appendChild(n); box.appendChild(o);
      p.split(/(\[[^\]]*\])/).forEach(x => { if (!x) return; const k = document.createElement("span"); if (x[0] === "[") { k.textContent = x.slice(1, -1); k.style.color = "#ffc94d"; } else k.textContent = x; n.appendChild(k); });
      if (lang === "en" && i < parts.length - 1) box.appendChild(document.createTextNode(" "));
      return n;
    }).filter(Boolean);
    for (let s = size; s > 14; s *= .96) { box.style.fontSize = s + "px"; if (box.scrollWidth <= w + 1 && box.offsetHeight <= h) break; }
    return { draw(s, at) { made.forEach((n, i) => { n.style.transform = `translateY(${112 * (1 - out4(ramp(s, at + i * .27, .6)))}%)`; }); box.style.display = s > at ? "block" : "none"; } };
  }

  function closing(parent, spec, g, stops, view) {
    const { W, H, u } = g, base = LAYOUT.close[shape(g)], lay = spec.board ? Object.assign({}, base, base.board) : Object.assign({ scale: 1 }, base);
    const under = layer(parent, W, H), c = layer(parent, W, H), globe = Globe(under, g), bx = bounds(stops), m = globe.seam(view, [(bx[0] + bx[2]) / 2, (bx[1] + bx[3]) / 2]), on = stops.map(p => [(p[0] - view[0]) * m.K + W / 2, (p[1] - view[1]) * m.K + H / 2]), way = route(on);
    const title = Title(parent, spec, lay, g), left = !lay.mid, LW = left ? lay.w * u : W - 140 * u;
    const line = Line(parent, `left:${left ? lay.x * u : 70 * u}px;top:${lay.line[0] * u}px;width:${LW}px;text-align:${left ? "left" : "center"};line-height:1.42;font-family:"Noto Serif SC",serif;font-weight:900;text-wrap:balance;text-shadow:0 2px 22px rgba(4,8,16,.95)`.replace('"Noto Serif SC"', g.lang === "en" ? '"Bodoni Moda","Noto Serif SC"' : '"Noto Serif SC"'), spec.line || "", lay.line[1] * u, LW, lay.line[2] * u, g.lang);
    const brand = el(parent, `position:absolute;left:0;width:${W}px;bottom:${(g.tall ? 84 : g.wide ? 26 : 14) * u}px;text-align:center;font-size:${(g.tall ? 30 : g.wide ? 24 : 20) * u}px;color:rgba(255,255,255,.5)`, spec.brand || "");
    // the circle it turns into: closed when the way closes, else with the part that is still to go
    const len = [0]; for (let i = 1; i < way.pts.length; i++) len.push(len[i - 1] + Math.hypot(way.pts[i][0] - way.pts[i - 1][0], way.pts[i][1] - way.pts[i - 1][1]));
    const R1 = 118 * u, total = len[len.length - 1] || 1, full = spec.loop ? TAU : TAU * .86, th = spec.loop ? Math.atan2(on[0][1] - m.y, on[0][0] - m.x) : -PI / 2 + TAU * .07, ring = way.pts.map((p, i) => { const a = th + full * len[i] / total; return [m.x + R1 * Math.cos(a), m.y + R1 * Math.sin(a)]; });
    const to = [[wrap(m.lon + 46 * RAD), clamp(m.lat + .04, -.9, .9)], [wrap(m.lon + 118 * RAD), clamp(m.lat + .14, -.9, .9)]], R0 = lay.globe[2] * u;
    return { draw(s) {
      const z = 1 - io2(ramp(s, 1.0, 1.75)), drift = Math.pow(ramp(s, 2, 3.6), 2), lat = clamp(m.lat, -50 * RAD, 50 * RAD);
      const v = globe.view(m, { z, lon: m.lon + 62 * RAD * drift, lat: lerp(m.lat, Math.sign(lat || 1) * Math.min(Math.abs(lat), 24 * RAD), io2(ramp(s, 2, 3.6))), cx: lay.globe[0] * u, cy: lay.globe[1] * u, R: R0 }); globe.draw(v, s); c.clearRect(0, 0, W, H);
      const here = clamp(1 - v.c * 2.4);
      globe.arc(v, [m.lon, m.lat], to[0], 1 - Math.pow(1 - ramp(s, 3.2, 1.3), 2), here); globe.arc(v, to[0], to[1], 1 - Math.pow(1 - ramp(s, 4.5, 2.2), 2), here);
      globe.place(v, m.lon, m.lat, s, here, "", true); if (s > 4.5) globe.place(v, to[0][0], to[0][1], s - 4.5, here, "", true);
      // the route, untangling into the circle, and the circle becoming the rim of the globe
      const k = io2(ramp(s, .4, .9)), lock = ramp(s, 2.68, .6), keep = spec.loop ? clamp(1 - lock * 1.6) : 1, a = smooth(ramp(s, .05, .5)) * keep;
      if (a > 0) {
        const r = lerp(R1, R0, 1 - smooth(v.c)), F = v.F; c.lineCap = "round"; c.lineJoin = "round"; c.shadowColor = "#ffc94d";
        for (const [wd, al, bl] of [[lerp(16, 12, k), .22, 28], [lerp(7, 4.5, 1 - v.c), lerp(.8, 1, k), 14]]) {
          c.beginPath(); if (z < 1 || k >= 1) c.arc(F[0], F[1], r, th, th + full); else way.pts.forEach((p, i) => { const x = lerp(p[0], ring[i][0], k), y = lerp(p[1], ring[i][1], k); i ? c.lineTo(x, y) : c.moveTo(x, y); });
          c.strokeStyle = GOLD(al * a); c.lineWidth = wd * u; c.shadowBlur = bl * u; c.stroke();
        }
        c.shadowBlur = 0;
        if (k < 1) on.forEach((p, i) => { const q = ring[way.at[i]]; c.globalAlpha = (1 - k) * a; c.fillStyle = "#ffc94d"; c.strokeStyle = "#0a111d"; c.lineWidth = 3 * u; c.beginPath(); c.arc(lerp(p[0], q[0], k), lerp(p[1], q[1], k), 9 * u, 0, TAU); c.fill(); c.stroke(); c.globalAlpha = 1; });
      }
      if (lock > 0 && lock < 1) { c.strokeStyle = `rgba(255,226,150,${(1 - lock) * .9})`; c.lineWidth = (10 * (1 - lock) + 1) * u; c.shadowColor = "#ffc94d"; c.shadowBlur = 40 * u; c.beginPath(); c.arc(v.F[0], v.F[1], R0 * (1 + .1 * out3(lock)), 0, TAU); c.stroke(); c.shadowBlur = 0; }
      title.draw(s, { from: 2.05, row: 2.26, turns: spec.board ? [3.14] : [], roll: 2.98, scale: lay.scale, alpha: s < 2 ? 0 : 1 });
      line.draw(s, 3.4); brand.style.opacity = ramp(s, 3.9, .6);
      return { film: v.film, map: v.map, last: 1 - io2(ramp(s, .05, .55)), route: 1 - ramp(s, .35, .2) };
    } };
  }
  return { opening, closing };
})();
