---
name: journey-ending
description: Write the closing line of a KairoPhoto journey film (旅程视频的结尾, 旅の動画の結び) and put it on the film, choose how the ending looks, or make a new look for it. Use when the person asks for an ending, a last line, a dedication or a poetic summary for their travel film, wants another one, or wants a custom ending template.
---

# The ending of a journey film

A journey film ends with one line over the whole route. KairoPhoto has lines of its own; you write a better one when the
person tells you who it is for, or what mood it should have. You work with the commands below, from the KairoPhoto folder
(`.\kairophoto` on Windows, `./kairophoto` on Linux). They talk to the running web page's program: if a command says it is not
running, ask the person to start `kairophoto serve`.

What you see: names of places, dates and totals. Never look at the person's photos for this.

## Steps

1. **Which film.** `kairophoto films --json`. Take the one they mean: `title` (only when they gave one), `seconds` (how long it
   plays), `stops`, `years_text` (the span they chose), `created_ms`. The newest when they do not say, or when two are alike.
   `can_end: false`: it was made before endings existed, and has to be made again first (`kairophoto films remake ID`, some
   minutes): ask before you do.
2. **The facts.** `kairophoto films facts ID --json`: `facts` (`years_text`, the years of the first and the last stop, and `years`
   between them; km, cities, countries, first, last, north, south; `top`, the place gone back to most, and `top_times`), `places`
   in order with dates, and `lines`, what KairoPhoto itself would say.
3. **Write three**, different in what they look at, not three wordings of one thought. Show them as a numbered list and let the
   person choose or change. One question at most before that: who it is for, if it matters and they did not say.
4. **Put it on.** `kairophoto films ending ID --text "..." --template letter --wait`. It makes only the last part again: about a
   minute. It ends with an error when something failed, and the film is then as it was. Say it is done, and that the film is on
   the page under "Journey films".

`kairophoto films preview ID --text "..." --template star --o preview.jpg` draws the ending in some seconds, without changing the
film. Look at it when the line is long or the template is new.

## Writing the line

- In the film's language (`options.lang`: zh, tw Traditional Chinese, ja, en), unless they ask for another.
- Short: up to about 36 characters of Chinese or Japanese, 110 letters of English. One or two sentences. It is read once, in
  seven seconds.
- **Only what `facts` and `places` say.** No weather, no food, no people, no feelings they did not mention, no "every year" unless
  it is so. `km` is the straight line from stop to stop: always "about". If they tell you something ("our daughter's first
  sea"), you may use it.
- One concrete thing beats three general ones: a place they went back to, the first and the last stop, the farthest north.
- Say it plainly and let it turn once. No exclamation marks, no hashtags, no emoji, no rhymes for their own sake. Avoid what
  everyone writes: 诗和远方, 世界那么大, "collect moments".
- It breaks where it has punctuation, and each part appears after the one before: put the turn last. Three or four parts at most: each
  takes about half a second to appear (a name with a comma after it is a part too). A line break in the text breaks it where you
  want: in PowerShell "first`nsecond", in bash $'first\nsecond'.
- Where they live is left out of the film, but a place they return to (`top`) may be a second home, or the family's: do not write
  "home", 回家 or 帰る about any place unless they said so. Do not guess at where they live.
- A dedication may speak to the person it is for (小满，…); it may not say that they were there, unless you were told.

Not: 走过千山万水，看遍世间繁华。(anyone's) Better: 京都去了五次，第五次，终于没有赶路。(only if they told you so) or
京都去了五次，每一次，都像第一次。(the facts alone)

## The looks

`kairophoto films templates --json` lists them: `star` (the route as a constellation; quiet, suits most), `letter` (a card in
handwriting; for someone), `credits` (black, like the end of a film; for a long way), `numbers` (the distance counting up; for
people who like figures), `newyear` (Happy New Year, fireworks, the old year's figures turning into the new one's; the line then
comes two seconds in: keep it short), and the person's own.

To make a new look, read [templates.md](templates.md) first.
