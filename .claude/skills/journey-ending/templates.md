# A look of one's own for the ending

One JavaScript file in the folder that `kairophoto films templates --json` gives as `folder`, named `<id>.js` (small letters,
figures, `-`). It is there at once: on the page, and for `--template <id>`. A template is a program that runs in the page and in
the film's renderer: write it yourself for the person; do not install one from elsewhere without showing them what it does.

The first line names it: `// KairoPhoto ending: <id> | <Chinese name> | <English name>`

```js
// KairoPhoto ending: dawn | 晨光 | Dawn
KP_ENDINGS.add({
  id: "dawn",
  // where the route's middle stands (parts of the picture) and how far out the camera goes (1: as it is, 2: half as large)
  place: g => ({ x: .5, y: g.tall ? .7 : .72, zoom: 1 }),
  // once: put the elements into el, which is as large as the film
  build(el, d, g, k) {
    const { W, H, u } = g;
    const sky = k.div(el, "inset:0;background:linear-gradient(180deg,#f6c9a0,#c9788d 45%,rgba(30,30,70,.35))");
    const w = W - 200 * u;
    const line = k.div(el, `left:${100 * u}px;top:${H * .16}px;width:${w}px;text-align:center;color:#2b1c33;line-height:1.5;text-wrap:balance`, k.words(d));
    line.className = d.lang === "en" ? "e-it" : "e-serif";
    k.fit(line, 76 * u, w, H * .28);
    const foot = k.div(el, `left:0;width:${W}px;top:${H * .16 + line.offsetHeight + 40 * u}px;text-align:center;color:#4a2f4a;font-size:${30 * u}px`, k.esc(d.stats.join(" · ")));
    // for every frame: s seconds after the camera has arrived (from -0.7 to about 7.4); pts: the stops on the screen [[x, y], ...]
    return (s, pts) => {
      sky.style.opacity = k.ease(k.ramp(s, -.6, 1.2)) * .9;
      k.reveal(line, s, .5, u);
      foot.style.opacity = k.ramp(s, 1 + .55 * d.clauses.length, .8);
    };
  },
});
```

**What lies under it**: a nearly black blue map (`#0a111d`, land `#1f2e45`), the route in glowing yellow (`#ffc94d`), dots at the stops. Thin
light colours over it turn a dirty grey. For a light look, first turn the picture round, then lay the paper over it:
`k.div(el, "inset:0;backdrop-filter:invert(1) hue-rotate(180deg)")`, then `k.div(el, "inset:0;background:rgba(253,248,238,.55)")`. To hide
the map, an opaque background; the route can then be drawn from `pts` in an `<svg>`.

The page is drawn by Chromium, the same for previews, the page and the film: `backdrop-filter`, `filter`, `mix-blend-mode`, `clip-path`, masks,
gradients, inline SVG with its filters, and canvas work. An `<svg>` that is scaled or whose shapes reach past its edge needs
`overflow:visible`.

**pts**: every stop in the order it was visited, places gone back to again and again, in pixels of the film. A way round the world
runs off the sides: some points lie outside the picture. Empty before the camera arrives is possible: do not count on `pts[0]`.

**d**: `clauses` (the line in the parts it is shown by), `stats` (`["2019–2027", "约 8 万公里", "24 座城市", "9 个国家"]`), `rows` (the same as
`[label, value]`, and the place gone back to most), `km`, `kmText`, `cities`, `countries`, `years`, `lang`, `brand`.

**g**: `W`, `H`; `u` (1 at 1080 px: multiply every size by it); `tall` (9:16), `wide` (16:9), neither: square.

**k**: `div(parent, css, html)`, `words(d)` (the line, its parts hidden until `reveal`), `fit(el, px, w, h)` (the largest type that
fits), `reveal(el, s, from, u)` (the parts one after the other from `s = from` on), `ramp(s, from, seconds)` (0 to 1), `ease`, `clamp`, `esc` (always, for text that goes into html),
`seeded(n)` (random numbers that are the same every time).

Type: the classes `e-serif`, `e-it` (Latin italic), `e-pen` (handwriting), `e-num` (tall figures); without one, a plain sans. They
have the right characters for the film's language. No fonts, pictures or anything else from the network.

Rules:
- The function returned by `build` draws the moment `s` and nothing else: no timers, no `Date`, no `Math.random`, no CSS
  animations or transitions. Frames are drawn one by one, and may be drawn twice.
- Leave the route to be seen: cover at most half of it, or dim it to no less than a third.
- The line is the largest thing, and can be read for five seconds at least: begin `reveal` by `s = .5` to `.9`; each part
  comes .55 s after the one before and takes .9 s, so four parts are there by `s = 3.5`.
- Keep words 60 `u` away from the edges; phones cover the lowest 100 `u` with their controls.

Then look at it, in every shape, early and late (`--at` is `s`: from -0.7 to 7.3, without it 7), and with a long line:

```
kairophoto films preview ID --template dawn --o a.jpg
kairophoto films preview ID --template dawn --size 1920x1080 --o b.jpg
kairophoto films preview ID --template dawn --size 1080x1080 --at 1 --o c.jpg
kairophoto films preview ID --template dawn --text "小满，从上海到伦敦，这条线画了很久很久，想一笔一笔，慢慢指给你看。" --o d.jpg
kairophoto films preview ID --template dawn --lang en --text "a line as long as they get, with a second part that goes on for a while, and a third" --o e.jpg
```

A mistake in the file stands in red on the preview, and the command ends with an error. A template is tried before it is put on a
film: with one that fails, `films ending` says so and the film stays as it was.
