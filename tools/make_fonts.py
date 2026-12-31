"""make_fonts.py <folder with the fonts' sources> <models folder> — models/fonts/*.woff2: the typefaces of the small posters.

All under the SIL Open Font License 1.1: from https://github.com/google/fonts (ofl/): Noto Serif SC (song), Noto Sans SC (hei),
Ma Shan Zheng (brush), Zhi Mang Xing (xing), ZCOOL XiaoWei (xiaowei), Long Cang (longcang), Bodoni Moda (bodoni, bodoni-i),
Cormorant Garamond (corm, corm-i), Archivo (arch), Anton (anton), JetBrains Mono (mono), Caveat (pen); LXGW WenKai (kai) from
https://github.com/lxgw/LxgwWenKai. The sources are named <short name>.ttf, their licences OFL-*.txt. The Chinese ones are cut
to the 6763 characters of GB 2312, kana, Latin and punctuation; variable ones to the weights used. A changed font may not keep
a reserved name (OFL, 3): each is named "KP <short name>" inside. Needs fonttools and brotli.
"""
import glob, os, shutil, sys
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

CHINESE = ("song", "hei", "brush", "xing", "xiaowei", "longcang", "kai")
LATIN = ("bodoni", "bodoni-i", "corm", "corm-i", "arch", "anton", "mono", "pen")
AXES = {"song": {"wght": (400, 900)}, "hei": {"wght": (400, 700)}, "bodoni": {"wght": (400, 700), "opsz": (11, 96)},
        "bodoni-i": {"wght": (400, 700), "opsz": (11, 96)}, "corm": {"wght": (400, 700)}, "corm-i": {"wght": (400, 700)}}


def chars(chinese):
    c = set(range(0x20, 0x250)) | set(map(ord, "‘’“”–—…•·′″€£¥°№×→←↑↓▸◂●○★☆♥✓☀☁☂"))
    if chinese:
        for hi in range(0xA1, 0xF8):
            for lo in range(0xA1, 0xFF):
                try: c.add(ord(bytes((hi, lo)).decode("gb2312")))
                except (UnicodeDecodeError, TypeError): pass
        c |= set(range(0x3000, 0x3100)) | set(range(0xFF00, 0xFF66)) | set(range(0xFE30, 0xFE50)) | set(map(ord, "町峠畑辻榊鷹澤廣櫻國龍臺灣"))
    return c


def main(src, out):
    out = os.path.join(out, "fonts")
    os.makedirs(out, exist_ok=True)
    for n in CHINESE + LATIN:
        f = TTFont(os.path.join(src, n + ".ttf"))
        o = subset.Options()
        o.layout_features = ["*"]; o.hinting = False; o.name_IDs = ["*"]; o.notdef_outline = True; o.drop_tables += ["DSIG", "meta"]
        s = subset.Subsetter(o); s.populate(unicodes=chars(n in CHINESE)); s.subset(f)
        if n in AXES and "fvar" in f:
            f = instancer.instantiateVariableFont(f, AXES[n])
        for r in list(f["name"].names):
            if r.nameID in (1, 3, 4, 6, 16, 17, 25): f["name"].setName(("KP-" if r.nameID in (6, 25) else "KP ") + n, r.nameID, r.platformID, r.platEncID, r.langID)
        f.flavor = "woff2"
        p = os.path.join(out, n + ".woff2"); f.save(p); print("%-10s %8d" % (n, os.path.getsize(p)))
    for l in glob.glob(os.path.join(src, "OFL-*.txt")): shutil.copy(l, out)


if __name__ == "__main__":
    main(*sys.argv[1:3])
