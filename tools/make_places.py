"""make_places.py <geonames folder> <models folder> [TSCharacters.txt] — models/places.tsv: the towns kairophoto names a photo's place after.

From GeoNames (CC BY 4.0, https://www.geonames.org/): cities1000.zip (every place of 1000 people or more),
admin1CodesASCII.txt (states and provinces), countryInfo.txt (countries). A Chinese name is kept when GeoNames has one
(the first name in Chinese characters among its alternate names; about a fifth of the places); countries get theirs
from the table below. With OpenCC's TSCharacters.txt (Apache-2.0, https://github.com/BYVoid/OpenCC) the Chinese
names are written in simplified characters (GeoNames mixes both).

places.tsv, one place a line: latitude, longitude, name, Chinese name, state, country code; then lines "#C code name
Chinese name" for the countries.

cities.tsv, the same with the population last, for the cities of 300 000 people or more (not the parts of a city,
GeoNames' PPLX): the journey film names a stop after the largest one near it ("Tokyo" rather than the district).
"""
import os, sys, zipfile

ZH_COUNTRY = {
    "CN": "中国", "TW": "中国台湾", "HK": "中国香港", "MO": "中国澳门", "US": "美国", "CA": "加拿大", "MX": "墨西哥", "JP": "日本",
    "KR": "韩国", "KP": "朝鲜", "SG": "新加坡", "MY": "马来西亚", "TH": "泰国", "VN": "越南", "PH": "菲律宾", "ID": "印度尼西亚",
    "IN": "印度", "AU": "澳大利亚", "NZ": "新西兰", "GB": "英国", "IE": "爱尔兰", "FR": "法国", "DE": "德国", "IT": "意大利",
    "ES": "西班牙", "PT": "葡萄牙", "NL": "荷兰", "BE": "比利时", "CH": "瑞士", "AT": "奥地利", "SE": "瑞典", "NO": "挪威",
    "DK": "丹麦", "FI": "芬兰", "IS": "冰岛", "PL": "波兰", "CZ": "捷克", "HU": "匈牙利", "GR": "希腊", "TR": "土耳其",
    "RU": "俄罗斯", "UA": "乌克兰", "IL": "以色列", "AE": "阿联酋", "SA": "沙特阿拉伯", "EG": "埃及", "ZA": "南非", "KE": "肯尼亚",
    "MA": "摩洛哥", "BR": "巴西", "AR": "阿根廷", "CL": "智利", "PE": "秘鲁", "CO": "哥伦比亚", "CU": "古巴", "KH": "柬埔寨",
    "LA": "老挝", "MM": "缅甸", "NP": "尼泊尔", "LK": "斯里兰卡", "MV": "马尔代夫", "MN": "蒙古", "KZ": "哈萨克斯坦",
    "HR": "克罗地亚", "RO": "罗马尼亚", "BG": "保加利亚", "RS": "塞尔维亚", "SK": "斯洛伐克", "SI": "斯洛文尼亚", "LU": "卢森堡",
    "MC": "摩纳哥", "VA": "梵蒂冈", "MT": "马耳他", "CY": "塞浦路斯", "QA": "卡塔尔", "JO": "约旦", "IR": "伊朗", "PK": "巴基斯坦",
    "BD": "孟加拉国", "FJ": "斐济", "PF": "法属波利尼西亚", "GU": "关岛", "PR": "波多黎各", "JM": "牙买加", "BS": "巴哈马",
    "CR": "哥斯达黎加", "PA": "巴拿马", "EC": "厄瓜多尔", "UY": "乌拉圭", "BO": "玻利维亚", "VE": "委内瑞拉", "TZ": "坦桑尼亚",
    "ET": "埃塞俄比亚", "NG": "尼日利亚", "TN": "突尼斯", "EE": "爱沙尼亚", "LV": "拉脱维亚", "LT": "立陶宛", "GE": "格鲁吉亚",
}


def cjk(s):
    return any("一" <= c <= "鿿" for c in s)


def simplifier(path):
    if not path:
        return lambda s: s
    table = {}
    for line in open(path, encoding="utf-8"):
        if line.startswith("#") or "\t" not in line:
            continue
        k, v = line.rstrip("\n").split("\t", 1)
        if len(k) == 1:
            table[ord(k)] = v.split(" ")[0]
    return lambda s: s.translate(table)


def main(src, out, ts=None):
    simple = simplifier(ts)
    admin = {}
    for line in open(os.path.join(src, "admin1CodesASCII.txt"), encoding="utf-8"):
        f = line.rstrip("\n").split("\t")
        if len(f) >= 3:
            admin[f[0]] = f[2]                      # "US.CA" -> California
    countries = {}
    for line in open(os.path.join(src, "countryInfo.txt"), encoding="utf-8"):
        if line.startswith("#"):
            continue
        f = line.rstrip("\n").split("\t")
        if len(f) > 4:
            countries[f[0]] = f[4]
    rows, cities = [], []
    text = zipfile.ZipFile(os.path.join(src, "cities1000.zip")).read("cities1000.txt").decode("utf-8")
    for line in text.splitlines():
        f = line.split("\t")
        zh = simple(next((a for a in f[3].split(",") if cjk(a)), ""))
        name = f[2] or f[1]                         # the ASCII name: no fonts needed
        row = "%.4f\t%.4f\t%s\t%s\t%s\t%s" % (float(f[4]), float(f[5]), name, zh, admin.get(f[8] + "." + f[10], ""), f[8])
        rows.append(row)
        pop = int(f[14] or 0)
        if pop >= 300000 and f[7] != "PPLX":
            cities.append(row + "\t%d" % pop)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "places.tsv"), "w", encoding="utf-8", newline="\n") as o:
        o.write("# GeoNames (CC BY 4.0, https://www.geonames.org/): places of 1000 people or more\n")
        for c, n in sorted(countries.items()):
            o.write("#C\t%s\t%s\t%s\n" % (c, n, ZH_COUNTRY.get(c, "")))
        o.write("\n".join(rows) + "\n")
    with open(os.path.join(out, "cities.tsv"), "w", encoding="utf-8", newline="\n") as o:
        o.write("# GeoNames (CC BY 4.0, https://www.geonames.org/): cities of 300 000 people or more, population last\n")
        for c, n in sorted(countries.items()):
            o.write("#C\t%s\t%s\t%s\n" % (c, n, ZH_COUNTRY.get(c, "")))
        o.write("\n".join(cities) + "\n")
    print(len(rows), "places,", sum(1 for r in rows if r.split("\t")[3]), "with a Chinese name;", len(cities), "cities")


if __name__ == "__main__":
    main(*sys.argv[1:4])
