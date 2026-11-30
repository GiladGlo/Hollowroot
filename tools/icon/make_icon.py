# Hollowroot app icon: an ancient tree whose hollow trunk glows like a doorway, roots spreading
# over a night-forest disc with a gold rim. Drawn at 1024 px with supersampling, saved as a multi-size .ico.
import math, random
from PIL import Image, ImageDraw, ImageFilter, ImageChops

S = 1024
random.seed(7)

def radial(size, inner, outer, cx, cy, r, power=1.0):
    im = Image.new("RGBA", (size, size))
    px = im.load()
    for y in range(size):
        for x in range(size):
            d = min(1.0, math.hypot(x - cx, y - cy) / r) ** power
            px[x, y] = tuple(int(inner[i] + (outer[i] - inner[i]) * d) for i in range(4))
    return im

def bez(p0, p1, p2, p3, n=40):
    pts = []
    for i in range(n + 1):
        t = i / n; u = 1 - t
        pts.append((u**3*p0[0] + 3*u*u*t*p1[0] + 3*u*t*t*p2[0] + t**3*p3[0],
                    u**3*p0[1] + 3*u*u*t*p1[1] + 3*u*t*t*p2[1] + t**3*p3[1]))
    return pts

def limb(draw, pts, w0, w1, col):
    for i in range(len(pts) - 1):
        t = i / (len(pts) - 1)
        w = w0 + (w1 - w0) * t
        draw.line([pts[i], pts[i + 1]], fill=col, width=max(1, int(w)))
        r = w / 2
        draw.ellipse([pts[i][0] - r, pts[i][1] - r, pts[i][0] + r, pts[i][1] + r], fill=col)

cx = cy = S // 2
R = 470

# ---- background disc: deep teal night, lighter near the glowing hollow
bg = radial(S, (52, 96, 92, 255), (10, 20, 30, 255), cx, cy + 60, R, 0.9)
mask = Image.new("L", (S, S), 0)
ImageDraw.Draw(mask).ellipse([cx - R, cy - R, cx + R, cy + R], fill=255)

art = Image.new("RGBA", (S, S), (0, 0, 0, 0))
art.paste(bg, (0, 0), mask)
d = ImageDraw.Draw(art)

# distant trees: soft dark silhouettes
for k in range(9):
    x = 120 + k * 100 + random.randint(-20, 20)
    h = random.randint(260, 380)
    base = cy + 250
    col = (18, 40, 44, 255)
    d.polygon([(x, base - h), (x - 55, base), (x + 55, base)], fill=col)
# ground mound
d.ellipse([cx - 520, cy + 230, cx + 520, cy + 620], fill=(20, 34, 30, 255))

# ---- the glow behind the hollow
glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
gd = ImageDraw.Draw(glow)
for i in range(30, 0, -1):
    a = int(10 + 6 * (30 - i))
    gd.ellipse([cx - 9 * i, cy + 90 - 11 * i, cx + 9 * i, cy + 90 + 11 * i], fill=(255, 190, 90, min(255, a // 3)))
glow = glow.filter(ImageFilter.GaussianBlur(40))
art = Image.alpha_composite(art, glow)
d = ImageDraw.Draw(art)

bark = (58, 40, 30, 255)
bark_hi = (96, 68, 46, 255)

# ---- crown: dark leafy masses
for (x, y, r) in [(cx - 220, cy - 250, 150), (cx + 220, cy - 260, 160), (cx, cy - 330, 190),
                  (cx - 320, cy - 120, 110), (cx + 330, cy - 120, 120), (cx - 110, cy - 190, 140), (cx + 120, cy - 190, 140)]:
    d.ellipse([x - r, y - r, x + r, y + r], fill=(26, 70, 52, 255))
for (x, y, r) in [(cx - 230, cy - 290, 90), (cx + 200, cy - 300, 100), (cx - 20, cy - 380, 110), (cx + 330, cy - 160, 60)]:
    d.ellipse([x - r, y - r, x + r, y + r], fill=(44, 104, 66, 255))

# ---- branches into the crown
limb(d, bez((cx - 60, cy - 20), (cx - 120, cy - 120), (cx - 200, cy - 160), (cx - 300, cy - 170)), 70, 18, bark)
limb(d, bez((cx + 60, cy - 20), (cx + 130, cy - 130), (cx + 220, cy - 170), (cx + 310, cy - 160)), 70, 18, bark)
limb(d, bez((cx, cy - 60), (cx - 10, cy - 160), (cx + 20, cy - 240), (cx, cy - 320)), 60, 16, bark)

# ---- trunk: a broad, flaring shape
trunk = [(cx - 110, cy - 60), (cx + 110, cy - 60), (cx + 150, cy + 160), (cx + 250, cy + 300),
         (cx - 250, cy + 300), (cx - 150, cy + 160)]
d.polygon(trunk, fill=bark)
# roots spreading over the ground
for side in (-1, 1):
    limb(d, bez((cx + side * 120, cy + 240), (cx + side * 220, cy + 290), (cx + side * 300, cy + 300), (cx + side * 400, cy + 350)), 70, 14, bark)
    limb(d, bez((cx + side * 60, cy + 270), (cx + side * 110, cy + 340), (cx + side * 170, cy + 370), (cx + side * 230, cy + 420)), 56, 12, bark)
# bark ridges
for k in range(-3, 4):
    if k == 0: continue
    x = cx + k * 32
    limb(d, bez((x, cy - 50), (x + k * 6, cy + 40), (x + k * 14, cy + 160), (x + k * 30, cy + 280)), 7, 4, bark_hi)

# ---- the hollow: an arched doorway glowing warm gold
hw, top, bot = 78, cy + 10, cy + 285
door = Image.new("L", (S, S), 0)
dd = ImageDraw.Draw(door)
dd.rectangle([cx - hw, top + hw, cx + hw, bot], fill=255)
dd.ellipse([cx - hw, top, cx + hw, top + 2 * hw], fill=255)
light = radial(S, (255, 244, 200, 255), (232, 130, 40, 255), cx, bot - 40, 250, 0.8)
art.paste(light, (0, 0), door)
d = ImageDraw.Draw(art)
# rim of the hollow
d.arc([cx - hw - 10, top - 10, cx + hw + 10, top + 2 * hw + 10], 180, 360, fill=bark_hi, width=14)
d.line([(cx - hw - 3, top + hw), (cx - hw - 3, bot)], fill=bark_hi, width=14)
d.line([(cx + hw + 3, top + hw), (cx + hw + 3, bot)], fill=bark_hi, width=14)
# a small wanderer silhouette with a sword, stepping into the light
fig = (28, 20, 16, 255)
fx, fy = cx - 6, bot - 4
d.ellipse([fx - 15, fy - 128, fx + 15, fy - 98], fill=fig)                    # head
d.polygon([(fx - 22, fy - 98), (fx + 20, fy - 98), (fx + 26, fy - 40), (fx - 26, fy - 40)], fill=fig)   # body / cloak
d.polygon([(fx - 26, fy - 40), (fx - 6, fy - 40), (fx - 14, fy), (fx - 30, fy)], fill=fig)   # legs
d.polygon([(fx + 6, fy - 40), (fx + 26, fy - 40), (fx + 30, fy), (fx + 14, fy)], fill=fig)
d.line([(fx + 22, fy - 70), (fx + 58, fy - 120)], fill=fig, width=8)        # sword
d.line([(fx + 14, fy - 66), (fx + 30, fy - 78)], fill=fig, width=8)
# light spilling onto the ground
spill = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(spill).ellipse([cx - 170, bot - 20, cx + 170, bot + 50], fill=(255, 200, 110, 120))
art = Image.alpha_composite(art, spill.filter(ImageFilter.GaussianBlur(18)))
d = ImageDraw.Draw(art)

# fireflies / motes
for k in range(14):
    a = random.uniform(0, 2 * math.pi); r = random.uniform(150, 400)
    x, y = cx + math.cos(a) * r, cy + 80 + math.sin(a) * r * 0.6
    s = random.uniform(5, 9)
    mote = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(mote).ellipse([x - s * 3, y - s * 3, x + s * 3, y + s * 3], fill=(255, 220, 120, 70))
    art = Image.alpha_composite(art, mote.filter(ImageFilter.GaussianBlur(6)))
    ImageDraw.Draw(art).ellipse([x - s / 2, y - s / 2, x + s / 2, y + s / 2], fill=(255, 240, 190, 255))

# clip everything to the disc
clip = Image.new("RGBA", (S, S), (0, 0, 0, 0))
clip.paste(art, (0, 0), mask)
art = clip
d = ImageDraw.Draw(art)
# gold rim with a dark outer edge
d.ellipse([cx - R - 22, cy - R - 22, cx + R + 22, cy + R + 22], outline=(30, 22, 14, 255), width=14)
d.ellipse([cx - R - 12, cy - R - 12, cx + R + 12, cy + R + 12], outline=(212, 164, 76, 255), width=22)
d.ellipse([cx - R + 6, cy - R + 6, cx + R - 6, cy + R - 6], outline=(255, 222, 140, 255), width=5)

art.save("hollowroot_1024.png")
sizes = [16, 24, 32, 48, 64, 128, 256]
art.save("hollowroot.ico", sizes=[(s, s) for s in sizes])
# preview strip at real sizes
strip = Image.new("RGBA", (sum(sizes) + 20 * len(sizes) + 20, 300), (40, 40, 46, 255))
x = 20
for s in sizes:
    strip.paste(art.resize((s, s), Image.LANCZOS), (x, 150 - s // 2), art.resize((s, s), Image.LANCZOS))
    x += s + 20
strip.save("preview_sizes.png")
print("ok")
