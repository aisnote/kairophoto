# make_world.py <natural earth folder> <models folder> — models/world.json: the world map of the journey video.
#
# From Natural Earth's 1:50m land, lakes and land borders (public domain, https://www.naturalearthdata.com/; GeoJSON from
# https://github.com/nvkelso/natural-earth-vector/tree/master/geojson): ne_50m_land, ne_50m_lakes,
# ne_50m_admin_0_boundary_lines_land. Each is drawn in the Web Mercator projection on a square W units wide (x 0..W from
# 180°W to 180°E, y 0..W from 85.05°N to 85.05°S) and written as an SVG path, with one decimal and points closer than
# 0.05 units dropped (0.6 for the borders, thin lines that need fewer points). Antarctica is left out: in this
# projection it is a huge pale band, and no journey goes there. journey.html places a latitude and longitude on the
# same square with the same formula.
import json, math, os, sys

W = 4096
LAT_MAX = 85.0511


def xy(lon, lat):
    lat = max(-LAT_MAX, min(LAT_MAX, lat))
    x = (lon + 180.0) / 360.0 * W
    y = (1 - math.log(math.tan(math.pi / 4 + math.radians(lat) / 2)) / math.pi) / 2 * W
    return x, y


def ring_path(coords, close, tol=0.05):
    out, last = [], None
    for lon, lat, *_ in coords:
        x, y = xy(lon, lat)
        if last and abs(x - last[0]) < tol and abs(y - last[1]) < tol:
            continue
        out.append((x, y))
        last = (x, y)
    if len(out) < 2:
        return ""
    s = "M%.1f %.1f" % out[0] + "".join("L%.1f %.1f" % p for p in out[1:])
    # relative steps would be shorter, but absolute ones keep the file easy to check
    return s + ("Z" if close else "")


def paths(geojson, close, tol=0.05):
    parts = []
    for f in geojson["features"]:
        g = f["geometry"]
        if g is None:
            continue
        if g["type"] == "Polygon":
            polys = [g["coordinates"]]
        elif g["type"] == "MultiPolygon":
            polys = g["coordinates"]
        elif g["type"] == "LineString":
            polys = [[g["coordinates"]]]
        elif g["type"] == "MultiLineString":
            polys = [g["coordinates"]]
        else:
            continue
        for poly in polys:
            for ring in poly:
                if max(pt[1] for pt in ring) < -56:     # Antarctica
                    continue
                p = ring_path(ring, close, tol)
                if p:
                    parts.append(p)
    return "".join(parts)


def main():
    src, out = sys.argv[1], sys.argv[2]
    load = lambda n: json.load(open(os.path.join(src, n + ".geojson"), encoding="utf-8"))
    world = {
        "source": "Natural Earth 1:50m (public domain): land, lakes, land borders; Web Mercator",
        "w": W,
        "land": paths(load("ne_50m_land"), True),
        "lakes": paths(load("ne_50m_lakes"), True),
        "borders": paths(load("ne_50m_admin_0_boundary_lines_land"), False, 0.6),   # thin lines: far fewer points do
    }
    os.makedirs(out, exist_ok=True)
    p = os.path.join(out, "world.json")
    with open(p, "w", encoding="utf-8") as f:
        json.dump(world, f, separators=(",", ":"))
    print(p, os.path.getsize(p), {k: len(v) for k, v in world.items() if k in ("land", "lakes", "borders")})


if __name__ == "__main__":
    main()
