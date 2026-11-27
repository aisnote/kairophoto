# Made-up photos for the KairoPhoto page's pictures (no one's real photos): skies, mountains, sea, a sun, with EXIF dates
# from 2015 to 2026, a camera, and GPS for a few places; some exact copies, near copies, dark and blurry ones.
import os, random, sys, datetime, shutil
from PIL import Image, ImageDraw, ImageFilter

out = sys.argv[1]
shutil.rmtree(out, ignore_errors=True)
os.makedirs(out)
rnd = random.Random(7)
PLACES = [(48.8566, 2.3522), (35.6762, 139.6503), (37.7749, -122.4194), (51.5074, -0.1278), (40.7128, -74.0060), (-33.8688, 151.2093),
          (31.2304, 121.4737), (64.1466, -21.9426)]
CAMERAS = [("Apple", "iPhone 15 Pro"), ("Google", "Pixel 8"), ("SONY", "ILCE-7M4"), ("Canon", "EOS R6")]

def dms(v):
    v = abs(v); d = int(v); m = int((v - d) * 60); s = round(((v - d) * 60 - m) * 60, 2)
    return (float(d), float(m), float(s))

def scene(w, h, seed):
    r = random.Random(seed)
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    # sky: a gradient between two colours of a time of day
    tops = [(40, 90, 170), (250, 140, 80), (20, 30, 70), (120, 180, 235), (190, 110, 160)]
    bots = [(150, 200, 240), (255, 210, 140), (90, 60, 120), (220, 235, 250), (250, 190, 150)]
    k = r.randrange(len(tops))
    t, b = tops[k], bots[k]
    for y in range(h):
        f = y / h
        d.line([(0, y), (w, y)], fill=tuple(int(t[i] + (b[i] - t[i]) * f) for i in range(3)))
    # a sun or moon
    if r.random() < .7:
        cx, cy, rad = r.randrange(w), r.randrange(h // 2), r.randrange(30, 90)
        d.ellipse([cx - rad, cy - rad, cx + rad, cy + rad], fill=(255, 240, 200) if k != 2 else (230, 230, 240))
    # mountains, two or three ranges
    for layer in range(r.randrange(2, 4)):
        base = int(h * (0.45 + 0.12 * layer)) + r.randrange(-40, 40)
        pts = [(0, h)]
        x = 0
        while x < w:
            pts.append((x, base - r.randrange(0, 220 - layer * 50)))
            x += r.randrange(60, 220)
        pts += [(w, base), (w, h)]
        shade = 60 + layer * 35 + r.randrange(-20, 20)
        col = (shade - 20, shade + 10 + r.randrange(0, 30), shade - 10) if r.random() < .6 else (shade, shade, shade + 20)
        d.polygon(pts, fill=col)
    # sea or a lake now and then
    if r.random() < .45:
        y0 = int(h * r.uniform(.7, .85))
        for y in range(y0, h):
            f = (y - y0) / max(1, h - y0)
            d.line([(0, y), (w, y)], fill=(int(30 + 40 * f), int(80 + 50 * f), int(140 + 50 * f)))
    # trees
    for _ in range(r.randrange(0, 12)):
        tx, ty = r.randrange(w), int(h * r.uniform(.75, .95))
        s = r.randrange(20, 60)
        d.polygon([(tx, ty - 3 * s), (tx - s, ty), (tx + s, ty)], fill=(20, r.randrange(60, 110), 40))
    # grass and rocks in the foreground, and the grain of a camera: a photo has detail
    for _ in range(1500):
        gx, gy = r.randrange(w), int(h * r.uniform(.8, 1))
        d.line([(gx, gy), (gx + r.randrange(-4, 5), gy - r.randrange(4, 16))], fill=(r.randrange(30, 90), r.randrange(80, 140), r.randrange(20, 60)))
    noise = Image.effect_noise((w // 5, h // 5), 70).convert("RGB").resize((w, h), Image.NEAREST).filter(ImageFilter.GaussianBlur(1.2))
    return Image.blend(img, noise, 0.18)

def save(img, path, when, cam, gps, quality=88):
    exif = Image.Exif()
    exif[0x010F], exif[0x0110] = cam
    exif[0x0132] = when.strftime("%Y:%m:%d %H:%M:%S")
    ifd = exif.get_ifd(0x8769)
    ifd[0x9003] = when.strftime("%Y:%m:%d %H:%M:%S")
    if gps:
        lat, lon = gps
        g = exif.get_ifd(0x8825)
        g[1] = "N" if lat >= 0 else "S"; g[2] = dms(lat); g[3] = "E" if lon >= 0 else "W"; g[4] = dms(lon)
    img.save(path, "JPEG", quality=quality, exif=exif)

start = datetime.datetime(2015, 3, 1)
n = 0
day = start
while n < 380:
    # an outing: a few to a dozen pictures within hours, at one place
    day += datetime.timedelta(days=rnd.randrange(20, 70), hours=rnd.randrange(0, 12))
    if day.year > 2026: break
    place = rnd.choice(PLACES)
    cam = rnd.choice(CAMERAS)
    t = day.replace(hour=rnd.randrange(7, 17), minute=rnd.randrange(60))
    folder = os.path.join(out, str(t.year), f"{t.month:02d}")
    os.makedirs(folder, exist_ok=True)
    for k in range(rnd.randrange(2, 9)):
        t += datetime.timedelta(minutes=rnd.randrange(1, 40))
        seed = n * 31 + 5
        img = scene(1600, 1200, seed)
        name = os.path.join(folder, f"IMG_{t:%Y%m%d}_{n:04d}.jpg")
        kind = rnd.random()
        if kind < .04:
            img = img.point(lambda v: v // 9)                      # taken by accident, in the dark
        elif kind < .08:
            img = img.filter(ImageFilter.GaussianBlur(14))         # shaken
        save(img, name, t, cam, place)
        n += 1
        if rnd.random() < .08:                                     # a burst: the same scene again, the hand moved a little
            t2 = t + datetime.timedelta(seconds=2)
            img2 = img.crop((8, 6, 1600, 1200)).resize((1600, 1200))
            save(img2, os.path.join(folder, f"IMG_{t2:%Y%m%d}_{n:04d}b.jpg"), t2, cam, place)
            n += 1
        if rnd.random() < .05:                                     # copied into another folder
            dup = os.path.join(out, "backup", os.path.basename(name))
            os.makedirs(os.path.dirname(dup), exist_ok=True)
            shutil.copy2(name, dup)
print(n, "pictures in", out)
