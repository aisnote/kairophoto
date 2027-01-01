"""make_fonts.py <folder with the fonts' sources> <models folder> — models/fonts/*.woff2: the typefaces of the small posters.

All under the SIL Open Font License 1.1: from https://github.com/google/fonts (ofl/): Noto Serif SC (song), Noto Sans SC (hei),
Ma Shan Zheng (brush), Zhi Mang Xing (xing), ZCOOL XiaoWei (xiaowei), Long Cang (longcang), Bodoni Moda (bodoni, bodoni-i),
Cormorant Garamond (corm, corm-i), Archivo (arch), Anton (anton), JetBrains Mono (mono), Caveat (pen); LXGW WenKai (kai) from
https://github.com/lxgw/LxgwWenKai. The sources are named <short name>.ttf, their licences OFL-*.txt. The Chinese ones are cut
to the 6763 characters of GB 2312, kana, Latin and punctuation; variable ones to the weights used. A changed font may not keep
a reserved name (OFL, 3): each is named "KP <short name>" inside. Needs fonttools and brotli. More names: only those fonts.
"""
import glob, os, re, shutil, sys
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

CHINESE = ("song", "hei", "brush", "xing", "xiaowei", "longcang", "kai")
# Traditional Chinese: Noto Serif TC, Noto Sans TC, LXGW WenKai TC (regular, bold), Cactus Classical Serif, Iansui;
# Japanese: Noto Serif JP, Noto Sans JP, Klee One, Yuji Boku, Yuji Syuku, Zen Antique, Yomogi (all in google/fonts, OFL 1.1)
TAIWAN = ("song-tc", "hei-tc", "kai-tc", "brush-tc", "xiaowei-tc", "pen-tc")
JAPAN = ("song-ja", "hei-ja", "kai-ja", "brush-ja", "xing-ja", "xiaowei-ja", "pen-ja")
LATIN = ("bodoni", "bodoni-i", "corm", "corm-i", "arch", "anton", "mono", "pen")
AXES = {"song": {"wght": (400, 900)}, "hei": {"wght": (400, 700)}, "bodoni": {"wght": (400, 700), "opsz": (11, 96)},
        "bodoni-i": {"wght": (400, 700), "opsz": (11, 96)}, "corm": {"wght": (400, 700)}, "corm-i": {"wght": (400, 700)}}
for x in ("tc", "ja"): AXES["song-" + x] = AXES["song"]; AXES["hei-" + x] = AXES["hei"]


def chars(chinese, name=""):
    c = set(range(0x20, 0x250)) | set(map(ord, "‘’“”–—…•·′″€£¥°№×→←↑↓▸◂●○★☆♥✓☀☁☂"))
    if name in TAIWAN or name in JAPAN:
        # Big5 level 1, or JIS levels 1 and 2; and all that tools/make_lang.js turns simplified characters into
        enc, rows = ("big5", range(0xA1, 0xC7)) if name in TAIWAN else ("shift_jis", list(range(0x81, 0xA0)) + list(range(0xE0, 0xEB)))
        for hi in rows:
            for lo in range(0x40, 0xFF):
                try: c.add(ord(bytes((hi, lo)).decode(enc)))
                except (UnicodeDecodeError, TypeError): pass
        js = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "web", "lang_tw.js"), encoding="utf-8").read()
        if name in TAIWAN:
            s = re.search(r'\nchars: "([^"]*)"', js).group(1); gb = set()
            for hi in range(0xB0, 0xF8):
                for lo in range(0xA1, 0xFF):
                    try: gb.add(bytes((hi, lo)).decode("gb2312"))
                    except UnicodeDecodeError: pass
            turned = dict(zip(s[::2], s[1::2])); c |= {ord(turned.get(x, x)) for x in gb}
        c |= set(range(0x3000, 0x3100)) | set(range(0xFF00, 0xFF66)) | set(range(0xFE30, 0xFE50)) | set(map(ord, "町峠畑辻榊"))
        # the towns of Japan, Taiwan and Hong Kong
        for l in open(os.path.join(MODELS, "places.tsv"), encoding="utf-8"):
            f = l.rstrip("\n").split("\t")
            if len(f) > 5 and f[5] in ("JP", "TW", "HK"): c |= {ord(x) for x in f[3]} | ({ord(turned.get(x, x)) for x in f[3]} if name in TAIWAN else set())
    elif chinese:
        for hi in range(0xA1, 0xF8):
            for lo in range(0xA1, 0xFF):
                try: c.add(ord(bytes((hi, lo)).decode("gb2312")))
                except (UnicodeDecodeError, TypeError): pass
        c |= set(range(0x3000, 0x3100)) | set(range(0xFF00, 0xFF66)) | set(range(0xFE30, 0xFE50)) | set(map(ord, "町峠畑辻榊鷹澤廣櫻國龍臺灣"))
    return c


def main(src, out, *only):
    global MODELS
    MODELS = out
    out = os.path.join(out, "fonts")
    os.makedirs(out, exist_ok=True)
    for n in (only or CHINESE + TAIWAN + JAPAN + LATIN):
        f = TTFont(os.path.join(src, n + ".ttf"))
        o = subset.Options()
        o.layout_features = ["*"]; o.hinting = False; o.name_IDs = ["*"]; o.notdef_outline = True; o.drop_tables += ["DSIG", "meta"]
        s = subset.Subsetter(o); s.populate(unicodes=chars(n in CHINESE, n)); s.subset(f)
        if n in AXES and "fvar" in f:
            f = instancer.instantiateVariableFont(f, AXES[n])
        for r in list(f["name"].names):
            if r.nameID in (1, 3, 4, 6, 16, 17, 25): f["name"].setName(("KP-" if r.nameID in (6, 25) else "KP ") + n, r.nameID, r.platformID, r.platEncID, r.langID)
        f.flavor = "woff2"
        p = os.path.join(out, n + ".woff2"); f.save(p); print("%-10s %8d" % (n, os.path.getsize(p)))
    for l in glob.glob(os.path.join(src, "OFL-*.txt")): shutil.copy(l, out)


if __name__ == "__main__":
    main(*sys.argv[1:])
