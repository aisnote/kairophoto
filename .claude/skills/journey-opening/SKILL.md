---
name: journey-opening
description: Think up how a KairoPhoto journey film opens (开场, hook, オープニング) and how its closing answers it (尾声, 締めくくり), and put both on the film. Use when the person wants a better, funnier or more personal opening, a hook for social media, or a last scene that echoes the first, for their travel film.
---

# The opening and the closing of a journey film

A film can open with a globe that comes down onto its map, and close with the map folding back into the globe. KairoPhoto does both
by itself, by fixed rules: `globe` always fits, `twist` ("around the world" that turns out to be one country) where it is so. You
are asked for something better: an idea that is only about this journey. You write words and choose cities; how it moves, looks and
sounds is KairoPhoto's, and stays so. That is what makes every film look as good as the last.

You work with the commands below, from the KairoPhoto folder (`.\kairophoto` on Windows, `./kairophoto` on Linux). If a command
says that the program is not running, ask the person to start `kairophoto serve`. You see place names, dates and totals. Never look at the person's photos for this.

## Steps

1. **Which film.** `kairophoto films --json`; the newest when they do not say. `can_end: false`: it has to be made again first
   (`kairophoto films remake ID`, some minutes): ask before you do.
2. **The facts.** `kairophoto films facts ID --json`: `facts`, `places` in order with dates, and `bookends`: what the rules would say.
   Find **the one true thing that surprises**. Not the largest number: a contrast. 2,000 km and the last stop is 57 km from the
   first. Eight cities, one state. Five countries in eleven days. The same town every March. Work it out from the places; check it twice.
3. **The opening sets it up and turns it.** The board says one thing, then flips to what is true. The line at the landing says it
   plainly. Two turns are better than one when there is a real step between.
4. **The closing answers it.** The board goes back to the first word, or on to the next one; the line makes peace with the joke.
   The route is a closed circle when `bookends` has `loop: true`, else a circle with a gap: the line has to fit what is seen.
5. **Show three ideas**, each in three lines: the board, the landing, the last line. Let the person choose or change. Say which facts they rest on.
6. **Look before you put it on.** Write the two files, draw them, and look at every picture:
   ```
   kairophoto films preview ID --opening-spec open.json --at 1.5 --o o1.jpg      also --at 3.0, 3.5 and 5.5
   kairophoto films preview ID --opening-spec open.json --closing-spec close.json --at 5.5 --o c1.jpg      also --at 2.9
   ```
   A picture with a preview of both shows the closing. Wrong: a word cut off or tiny, a city's name over the title, a landing line that covers the route.
7. **Put it on.** `kairophoto films opening ID --spec open.json --wait`, then `kairophoto films closing ID --spec close.json --wait`: about a minute
   each; the rest of the film is not touched. Back to the rules' own: `--style globe`. None: `--style none`.

## The files

```json
{ "tag": "年度旅行报告",
  "board": { "before": "环游", "after": "", "levels": ["世界", "美国", "加州"] },
  "cities": [ { "name": "巴黎", "lat": 48.9, "lon": 2.4 }, { "name": "东京", "lat": 35.7, "lon": 139.7 } ],
  "big": "就绕了这么一小圈" }
```
```json
{ "tag": "新年计划",
  "board": { "before": "环游", "after": "", "levels": ["加州", "世界"] },
  "line": "走得不远，却把这一年，走成了[圆]。" }
```

- All of it in the film's language (`lang`: zh, tw Traditional Chinese, ja, en). Leave out what should stay as the rules have it.
- `board`: `before` and `after` stay (4 characters at most each), `levels` turn: two or three in the opening, two in the closing, 10 characters or 20
  letters at most; **2 to 4 characters look best**. Without a board, the opening shows the film's figures.
- `cities` (2 to 5): what the golden flight touches while the globe turns, before the turn. Places one dreams of, not places of
  the film: what is flown there is a wish. Those on the far side of the globe are seen best; some may be left out when they do not come by in time.
- `big`: the landing, 14 characters or 28 letters. Below it stand the stops and km, which are KairoPhoto's own.
- `line`: 34 characters or 68 letters, in two or three parts with punctuation between; `[..]` is the word it turns on, in gold.
- The year, the figures and the distances cannot be set: they are what they are.

## What makes it good, and the same quality every time

- **Only what is so.** No plan, wish or feeling put into the person's mouth as if it were a fact. "Around the world" as a joke is fine when
  the next flip takes it back; say to the person that it is a joke in their name.
- The joke is on the one who tells it, never on a place or its people.
- One idea. If it needs explaining, it is not the one.
- The opening is read in a second a piece: short words. No exclamation marks, no emoji, no hashtags.
- Opening and closing are one pair: the same board, the same word coming back. Do not write them apart.
- Do not say where they live, and do not guess at it. "Home" only if they said so.
- If nothing surprises, say so and leave `globe`: a calm opening is better than a forced one.
