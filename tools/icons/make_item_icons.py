# Hollowroot - draws the 24 gear icons (8 slots x 3 depth tiers) in a painted, outlined style.
# Output: assets/icons/<slot>_<tier>.png (128 px, transparent). A ChatGPT icon with the same name can replace any of them.
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

S = 512
OUT = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "icons")
INK = (22, 15, 12)

class Canvas:
    def __init__(self):
        self.c = np.zeros((S, S, 3), np.float32); self.a = np.zeros((S, S), np.float32)
    def over(self, rgb, alpha):
        a = np.clip(alpha, 0, 1)
        rgb = np.broadcast_to(np.asarray(rgb, np.float32), (S, S, 3)) if np.ndim(rgb) == 1 else rgb
        self.c = rgb * a[..., None] + self.c * (1 - a[..., None]); self.a = a + self.a * (1 - a)
    def merge(self, other):
        self.c = other.c + self.c * (1 - other.a[..., None]); self.a = other.a + self.a * (1 - other.a)
    def rotate(self, deg, center=(S / 2, S / 2)):
        out = Canvas()
        for k in range(3):
            out.c[..., k] = np.asarray(Image.fromarray(self.c[..., k]).rotate(deg, Image.BICUBIC, center=center))
        out.a = np.asarray(Image.fromarray(self.a).rotate(deg, Image.BICUBIC, center=center))
        return out
    def fit(self, fill=0.9):
        """crop to the drawn pixels and scale up so every icon fills the same square"""
        ys, xs = np.where(self.a > 0.02)
        if len(xs) == 0: return self
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        side = max(x1 - x0, y1 - y0) / fill; cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        box = (cx - side / 2, cy - side / 2, cx + side / 2, cy + side / 2)
        out = Canvas()
        for k in range(3): out.c[..., k] = np.asarray(Image.fromarray(self.c[..., k]).transform((S, S), Image.EXTENT, box, Image.BICUBIC))
        out.a = np.asarray(Image.fromarray(self.a).transform((S, S), Image.EXTENT, box, Image.BICUBIC))
        return out
    def image(self, size=128):
        a = np.clip(self.a, 0, 1); c = np.clip(self.c, 0, 255)
        big = np.dstack([c, a * 255]).astype(np.uint8)
        im = Image.fromarray(big, "RGBA")
        # premultiplied resample
        pm = np.dstack([c, a * 255]).astype(np.float32)
        chans = [Image.fromarray(pm[..., k]).resize((size, size), Image.LANCZOS) for k in range(4)]
        arr = np.dstack([np.asarray(ch) for ch in chans]); al = np.clip(arr[..., 3], 0, 255)
        col = np.where(al[..., None] > 0.5, arr[..., :3] / np.maximum(al[..., None] / 255, 1e-3), 0)
        return Image.fromarray(np.dstack([np.clip(col, 0, 255), al]).astype(np.uint8), "RGBA")

def M(draw_fn, blur=1.0):
    im = Image.new("L", (S, S), 0); draw_fn(ImageDraw.Draw(im))
    if blur: im = im.filter(ImageFilter.GaussianBlur(blur))
    return np.asarray(im, np.float32) / 255
def poly(pts): return M(lambda d: d.polygon([tuple(p) for p in pts], fill=255))
def ell(box): return M(lambda d: d.ellipse(box, fill=255))
def rrect(box, r): return M(lambda d: d.rounded_rectangle(box, r, fill=255))
def line(pts, w): return M(lambda d: d.line([tuple(p) for p in pts], fill=255, width=int(w), joint="curve"))
def ring(box, w): return M(lambda d: d.ellipse(box, outline=255, width=int(w)))
def arc(box, a0, a1, w): return M(lambda d: d.arc(box, a0, a1, fill=255, width=int(w)))
def dilate(m, r):
    im = Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(2 * r + 1)).filter(ImageFilter.GaussianBlur(1))
    return np.asarray(im, np.float32) / 255

yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
def grad(c0, c1, p0, p1):
    d = np.array(p1, np.float32) - np.array(p0, np.float32); L = (d ** 2).sum()
    t = np.clip(((xx - p0[0]) * d[0] + (yy - p0[1]) * d[1]) / L, 0, 1)[..., None]
    return np.array(c0, np.float32) * (1 - t) + np.array(c1, np.float32) * t
def lit(base, bbox, k=0.45):
    """base colour lit from the top-left: lighter there, darker bottom-right"""
    x0, y0, x1, y1 = bbox
    b = np.array(base, np.float32)
    return grad(np.minimum(255, b * (1 + k) + 18), b * (1 - k * 0.9), (x0, y0), (x1, y1))

def part(cv, mask, fill, ow=9, ink=INK):
    if ow: cv.over(ink, dilate(mask, ow))
    cv.over(fill, mask)
def shine(cv, mask, a=0.55, col=(255, 255, 240)): cv.over(col, mask * a)
def glow(cv, cx, cy, r, col, a=0.8):
    d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2); cv.over(col, np.clip(1 - d / r, 0, 1) ** 2 * a)

# ------------------------------------------------------------------ swords (drawn upright, rotated 45 deg)
def sword(tier):
    cv = Canvas(); cx = 256
    L = [250, 300, 320][tier]; bw = [26, 30, 34][tier]
    tip, base = 40, 40 + L
    steel = [(190, 196, 204), (205, 210, 220), (70, 78, 96)][tier]
    blade = poly([(cx, tip), (cx + bw, tip + 60), (cx + bw, base), (cx - bw, base), (cx - bw, tip + 60)])
    part(cv, blade, lit(steel, (cx - bw, tip, cx + bw, base), 0.5))
    shine(cv, poly([(cx, tip + 8), (cx + 4, tip + 60), (cx + 4, base - 6), (cx - 2, base - 6), (cx - 2, tip + 60)]), 0.5)
    if tier >= 1: cv.over((60, 64, 74), line([(cx, tip + 70), (cx, base - 20)], 7) * 0.6)      # fuller
    if tier == 2:
        for i in range(5):                                                                    # glowing runes
            y = tip + 90 + i * 42
            glow(cv, cx, y, 26, (90, 230, 255), 0.55)
            cv.over((200, 255, 255), line([(cx - 8, y - 9), (cx + 8, y), (cx - 8, y + 9)], 5))
    gw = [70, 92, 104][tier]; gy = base
    gcol = [(120, 110, 100), (196, 150, 70), (226, 180, 70)][tier]
    if tier == 2: guard = poly([(cx - gw, gy - 6), (cx - gw + 14, gy - 22), (cx, gy - 8), (cx + gw - 14, gy - 22), (cx + gw, gy - 6), (cx + gw - 10, gy + 18), (cx, gy + 22), (cx - gw + 10, gy + 18)])
    else: guard = rrect((cx - gw, gy - 12, cx + gw, gy + 14), 10)
    part(cv, guard, lit(gcol, (cx - gw, gy - 20, cx + gw, gy + 20)))
    if tier == 2: part(cv, ell((cx - 14, gy - 12, cx + 14, gy + 16)), lit((220, 40, 50), (cx - 14, gy - 12, cx + 14, gy + 16)), 5); shine(cv, ell((cx - 7, gy - 6, cx, gy + 1)), 0.8)
    hl = [70, 84, 90][tier]
    grip = rrect((cx - 15, gy + 14, cx + 15, gy + 14 + hl), 6)
    part(cv, grip, lit([(110, 70, 40), (80, 52, 34), (40, 34, 46)][tier], (cx - 15, gy, cx + 15, gy + hl)))
    for i in range(5):
        y = gy + 22 + i * hl / 5
        cv.over((30, 20, 14), line([(cx - 14, y), (cx + 14, y + 8)], 4) * 0.6)
    py = gy + 14 + hl
    part(cv, ell((cx - 20, py - 6, cx + 20, py + 30)), lit(gcol, (cx - 20, py - 6, cx + 20, py + 30)))
    shine(cv, ell((cx - 9, py, cx - 1, py + 8)), 0.6)
    out = cv.rotate(-45)
    return out

# ------------------------------------------------------------------ bows (upright arc, rotated)
def bow(tier):
    cv = Canvas(); cx = 236
    H = [380, 410, 430][tier]; top, bot = 256 - H / 2, 256 + H / 2
    wood = [(156, 110, 60), (110, 70, 40), (70, 50, 40)][tier]
    pts_o, pts_i = [], []
    for i in range(41):
        t = i / 40; y = top + (bot - top) * t
        bend = math.sin(t * math.pi)
        rec = (-math.sin(t * math.pi * 2) * 0 if tier == 0 else (1 - bend) ** 3 * 34)          # recurve tips flick back
        x = cx - 80 * bend + rec
        w = 7 + 13 * bend
        pts_o.append((x - w, y)); pts_i.append((x + w, y))
    limb = poly(pts_o + pts_i[::-1])
    tips = (pts_o[0], pts_o[-1])
    # string first (behind)
    sx = cx + (34 if tier else 0) + 4
    cv.over((40, 34, 30), dilate(line([(pts_i[0][0] - 4, top + 4), (pts_i[-1][0] - 4, bot - 4)], 4), 2))
    cv.over((236, 228, 206), line([(pts_i[0][0] - 4, top + 4), (pts_i[-1][0] - 4, bot - 4)], 4))
    part(cv, limb, lit(wood, (cx - 100, top, cx + 30, bot), 0.5))
    shine(cv, line([(p[0] + 5, p[1]) for p in pts_o[6:35]], 4), 0.35)
    g0, g1 = 256 - 40, 256 + 40                                                                  # grip
    part(cv, rrect((cx - 102, g0, cx - 58, g1), 8), lit([(120, 80, 50), (60, 40, 30), (40, 70, 60)][tier], (cx - 100, g0, cx - 60, g1)), 7)
    for i in range(6): cv.over((25, 18, 12), line([(cx - 100, g0 + 8 + i * 13), (cx - 60, g0 + 14 + i * 13)], 3) * 0.6)
    if tier == 2:                                                                                # bone tips + gold bands
        for (tx, ty), d in ((pts_o[0], 1), (pts_o[-1], -1)):
            part(cv, poly([(tx + 6, ty), (tx + 30, ty - d * 6), (tx + 14, ty + d * 40)]), lit((230, 220, 190), (tx, ty - 10, tx + 30, ty + 40)), 6)
        for yb in (256 - 70, 256 + 70):
            part(cv, rrect((cx - 104, yb - 7, cx - 56, yb + 7), 4), lit((220, 176, 70), (cx - 104, yb - 7, cx - 56, yb + 7)), 5)
    elif tier == 1:
        for yb in (256 - 52, 256 + 52): part(cv, rrect((cx - 100, yb - 5, cx - 60, yb + 5), 3), lit((150, 150, 160), (cx - 100, yb - 5, cx - 60, yb + 5)), 4)
    # arrow nocked
    ay = 256
    cv.over(INK, dilate(line([(cx - 150, ay), (sx + 40, ay)], 7), 4))
    cv.over((170, 130, 80), line([(cx - 150, ay), (sx + 40, ay)], 7))
    part(cv, poly([(cx - 178, ay), (cx - 146, ay - 14), (cx - 146, ay + 14)]), lit((200, 205, 215), (cx - 178, ay - 14, cx - 146, ay + 14)), 5)
    part(cv, poly([(sx + 10, ay), (sx + 46, ay - 18), (sx + 54, ay - 18), (sx + 30, ay)]), (220, 70, 60) if tier == 2 else (230, 230, 220), 4)
    part(cv, poly([(sx + 10, ay), (sx + 46, ay + 18), (sx + 54, ay + 18), (sx + 30, ay)]), (220, 70, 60) if tier == 2 else (230, 230, 220), 4)
    return cv.rotate(-40)

# ------------------------------------------------------------------ helms
def helm(tier):
    cv = Canvas()
    if tier == 0:
        dome = M(lambda d: d.chord((96, 110, 416, 420), 180, 360, fill=255))
        part(cv, dome, lit((140, 94, 56), (96, 110, 416, 270)))
        part(cv, rrect((86, 252, 426, 300), 18), lit((112, 74, 44), (86, 252, 426, 300)))
        part(cv, poly([(110, 290), (170, 290), (160, 380), (120, 372)]), lit((112, 74, 44), (110, 290, 170, 380)), 8)   # ear flaps
        part(cv, poly([(342, 290), (402, 290), (392, 372), (352, 380)]), lit((112, 74, 44), (342, 290, 402, 380)), 8)
        for x in range(120, 400, 28): cv.over((70, 44, 26), ell((x, 270, x + 10, 280)))
        cv.over((70, 44, 26), arc((140, 140, 372, 400), 200, 340, 5) * 0.8)
        shine(cv, M(lambda d: d.chord((150, 140, 300, 300), 200, 260, fill=255)), 0.3)
    elif tier == 1:
        dome = M(lambda d: d.chord((90, 80, 422, 430), 180, 360, fill=255))
        part(cv, dome, lit((176, 182, 192), (90, 80, 422, 260), 0.55))
        part(cv, rrect((80, 246, 432, 290), 12), lit((150, 154, 164), (80, 246, 432, 290)))
        part(cv, poly([(236, 250), (276, 250), (270, 420), (242, 420)]), lit((160, 166, 176), (236, 250, 276, 420)), 8)   # nasal
        part(cv, poly([(240, 82), (272, 82), (268, 250), (244, 250)]), lit((196, 200, 210), (240, 82, 272, 250)), 6)    # ridge
        for x in range(104, 420, 40): part(cv, ell((x, 258, x + 16, 274)), lit((220, 222, 228), (x, 258, x + 16, 274)), 3)
        shine(cv, M(lambda d: d.chord((130, 110, 280, 260), 195, 255, fill=255)), 0.45)
        part(cv, poly([(96, 286), (150, 286), (140, 420), (100, 400)]), lit((150, 154, 164), (96, 286, 150, 420)), 8)
        part(cv, poly([(362, 286), (416, 286), (412, 400), (372, 420)]), lit((150, 154, 164), (362, 286, 416, 420)), 8)
    else:
        plume = poly([(250, 60), (300, 20), (380, 40), (420, 110), (330, 80), (270, 110)])
        part(cv, plume, grad((240, 70, 60), (140, 20, 30), (260, 20), (420, 110)), 8)
        body = rrect((116, 90, 396, 450), 70)
        part(cv, body, lit((150, 156, 168), (116, 90, 396, 450), 0.55))
        part(cv, rrect((140, 230, 372, 262), 10), (24, 18, 22), 0)                                     # eye slit
        cv.over((255, 150, 60), rrect((150, 240, 362, 252), 6) * 0.35)
        part(cv, poly([(246, 262), (266, 262), (266, 440), (246, 440)]), lit((214, 172, 70), (246, 262, 266, 440)), 5)
        for y in range(300, 430, 26):
            for x in (190, 216, 296, 322): cv.over((30, 24, 28), ell((x - 6, y - 6, x + 6, y + 6)))
        part(cv, rrect((112, 94, 400, 124), 14), lit((222, 180, 74), (112, 94, 400, 124)), 6)            # gold trim
        part(cv, rrect((112, 420, 400, 452), 14), lit((222, 180, 74), (112, 420, 400, 452)), 6)
        shine(cv, rrect((150, 130, 190, 220), 18), 0.4)
    return cv

# ------------------------------------------------------------------ chest armour
def torso(pad=0):
    return poly([(150 - pad, 110), (210, 96), (256, 140), (302, 96), (362 + pad, 110), (430 + pad, 180), (392, 250), (368, 230), (372, 440), (140, 440), (144, 230), (120, 250), (82 - pad, 180)])
def armor(tier):
    cv = Canvas()
    if tier == 0:
        t = torso(); part(cv, t, lit((196, 172, 130), (82, 96, 430, 440)))
        for y in range(160, 440, 40): cv.over((120, 98, 70), line([(140, y), (372, y)], 5) * 0.7)
        for x in range(180, 372, 46): cv.over((120, 98, 70), line([(x, 150), (x, 440)], 5) * 0.7)
        part(cv, poly([(210, 96), (256, 140), (302, 96), (256, 200)]), (80, 60, 44), 5)
        part(cv, rrect((140, 330, 372, 356), 8), lit((120, 80, 50), (140, 330, 372, 356)), 6)
        part(cv, rrect((240, 326, 272, 360), 5), lit((200, 180, 120), (240, 326, 272, 360)), 4)
    elif tier == 1:
        t = torso(); part(cv, t, lit((150, 156, 166), (82, 96, 430, 440), 0.5))
        for y in range(120, 445, 16):                                                            # mail rings
            off = 8 if (y // 16) % 2 else 0
            for x in range(80 + off, 440, 16):
                cv.over((70, 74, 84), ring((x - 7, y - 7, x + 7, y + 7), 3) * t * 0.75)
        part(cv, poly([(210, 96), (256, 140), (302, 96), (256, 190)]), (40, 36, 40), 5)
        part(cv, rrect((140, 320, 372, 348), 8), lit((96, 62, 40), (140, 320, 372, 348)), 6)
        part(cv, rrect((238, 316, 274, 352), 5), lit((210, 210, 220), (238, 316, 274, 352)), 4)
        shine(cv, poly([(170, 140), (200, 130), (200, 300), (176, 300)]), 0.18)
    else:
        t = torso(12); part(cv, t, lit((120, 128, 144), (70, 96, 440, 440), 0.5))
        for r_, y in enumerate(range(150, 440, 30)):                                              # scales
            off = 15 if r_ % 2 else 0
            for x in range(70 + off, 450, 30):
                sc = M(lambda d, x=x, y=y: d.chord((x - 16, y - 18, x + 16, y + 18), 0, 180, fill=255), 0.8) * t
                cv.over((30, 30, 40), dilate(sc, 2) * t * 0.8); cv.over(lit((170, 178, 194), (x - 16, y, x + 16, y + 18), 0.5), sc)
        part(cv, poly([(150 - 12, 110), (210, 96), (230, 130), (120, 190), (82 - 12, 180)]), lit((222, 180, 74), (70, 96, 230, 190)), 7)   # gold pauldrons
        part(cv, poly([(362 + 12, 110), (302, 96), (282, 130), (392, 190), (430 + 12, 180)]), lit((222, 180, 74), (282, 96, 442, 190)), 7)
        part(cv, ell((226, 160, 286, 220)), lit((222, 180, 74), (226, 160, 286, 220)), 6)
        part(cv, ell((242, 176, 270, 204)), lit((60, 140, 230), (242, 176, 270, 204)), 4)
    return cv

# ------------------------------------------------------------------ gloves
def hand(cv, col, ow=9, steel=False):
    palm = rrect((150, 200, 340, 380), 40)
    fingers = [rrect((150 + i * 48, 70 + (0, -18, -10, 20)[i], 192 + i * 48, 240), 20) for i in range(4)]
    thumb = poly([(330, 280), (420, 210), (450, 236), (360, 330)])
    for f in fingers: part(cv, f, lit(col, (150, 50, 340, 240)), ow)
    part(cv, thumb, lit(col, (330, 210, 450, 330)), ow)
    part(cv, palm, lit(col, (150, 200, 340, 380)), ow)
    if steel:
        for i in range(4):
            for k in range(3):
                y = 90 + (0, -18, -10, 20)[i] + k * 48
                cv.over((40, 40, 50), line([(152 + i * 48, y), (190 + i * 48, y)], 4) * 0.8)
def gloves(tier):
    cv = Canvas()
    if tier == 0:
        hand(cv, (150, 100, 60))
        part(cv, rrect((140, 370, 350, 450), 16), lit((120, 80, 46), (140, 370, 350, 450)))
        for x in range(160, 340, 26): cv.over((70, 44, 26), ell((x, 400, x + 9, 409)))
    elif tier == 1:
        hand(cv, (120, 84, 54))
        part(cv, rrect((130, 340, 360, 470), 20), lit((96, 62, 40), (130, 340, 360, 470)))
        for y in (360, 410): part(cv, rrect((126, y, 364, y + 22), 6), lit((170, 174, 184), (126, y, 364, y + 22)), 5)
        part(cv, ell((228, 356, 260, 388)), lit((200, 160, 70), (228, 356, 260, 388)), 4)
    else:
        hand(cv, (160, 166, 180), steel=True)
        part(cv, poly([(170, 220), (330, 220), (350, 300), (150, 300)]), lit((190, 196, 210), (150, 220, 350, 300)), 7)
        part(cv, rrect((120, 330, 370, 470), 22), lit((140, 146, 160), (120, 330, 370, 470)))
        part(cv, rrect((116, 330, 374, 356), 8), lit((222, 180, 74), (116, 330, 374, 356)), 5)
        for x in (150, 210, 270, 330): part(cv, poly([(x, 222), (x + 14, 196), (x + 28, 222)]), lit((222, 180, 74), (x, 196, x + 28, 222)), 4)
    return cv

# ------------------------------------------------------------------ boots
def boot_shape(): return poly([(170, 70), (300, 70), (300, 300), (420, 340), (440, 400), (430, 440), (150, 440), (160, 300)])
def boots(tier):
    cv = Canvas()
    b = boot_shape()
    if tier == 0:
        part(cv, b, lit((140, 94, 56), (150, 70, 440, 440)))
        part(cv, rrect((140, 410, 446, 452), 12), lit((70, 46, 30), (140, 410, 446, 452)))
        cv.over((90, 60, 36), line([(180, 140), (290, 140)], 6)); cv.over((90, 60, 36), line([(180, 200), (290, 200)], 6))
        for y in range(120, 300, 30): cv.over((60, 40, 26), ell((226, y, 238, y + 10)))
    elif tier == 1:
        part(cv, b, lit((96, 70, 50), (150, 70, 440, 440)))
        part(cv, rrect((150, 56, 320, 130), 16), lit((130, 96, 60), (150, 56, 320, 130)))           # folded cuff
        for y in (200, 270): part(cv, rrect((154, y, 306, y + 24), 6), lit((60, 44, 34), (154, y, 306, y + 24)), 5); part(cv, rrect((270, y - 2, 296, y + 26), 4), lit((190, 190, 200), (270, y, 296, y + 26)), 3)
        part(cv, rrect((140, 410, 446, 452), 12), lit((50, 36, 28), (140, 410, 446, 452)))
    else:
        part(cv, b, lit((150, 156, 170), (150, 70, 440, 440), 0.55))
        part(cv, ell((180, 120, 300, 230)), lit((180, 186, 200), (180, 120, 300, 230)), 7)            # knee cop
        part(cv, ell((214, 150, 266, 200)), lit((222, 180, 74), (214, 150, 266, 200)), 5)
        for y in range(250, 420, 36): cv.over((50, 52, 62), line([(162, y), (300, y + 8)], 5) * 0.8)
        part(cv, poly([(300, 330), (420, 350), (436, 400), (300, 400)]), lit((180, 186, 200), (300, 330, 436, 400)), 6)
        part(cv, rrect((140, 410, 446, 452), 12), lit((70, 70, 80), (140, 410, 446, 452)))
        part(cv, rrect((158, 64, 312, 92), 8), lit((222, 180, 74), (158, 64, 312, 92)), 5)
    shine(cv, poly([(190, 90), (210, 90), (206, 380), (190, 380)]), 0.25)
    return cv

# ------------------------------------------------------------------ rings
def rings(tier):
    cv = Canvas()
    metal = [(196, 110, 64), (206, 212, 222), (232, 186, 70)][tier]
    outer, w = (110, 170, 402, 462), [46, 42, 50][tier]
    band = ring(outer, w)
    cv.over(INK, dilate(band, 9)); cv.over(lit(metal, (110, 170, 402, 462), 0.6), band)
    shine(cv, arc((126, 186, 386, 446), 200, 250, 12), 0.7)
    cv.over((0, 0, 0), arc((150, 210, 362, 422), 20, 160, 10) * 0.25)
    if tier == 0:
        part(cv, rrect((206, 148, 306, 206), 16), lit(metal, (206, 148, 306, 206)), 8)
        cv.over((120, 60, 30), line([(226, 176), (286, 176)], 6))
    else:
        r = [0, 44, 74][tier]; gc = [(0, 0, 0), (70, 140, 240), (220, 40, 50)][tier]
        cx, cy = 256, 170 - r * 0.3
        part(cv, ell((cx - r - 20, cy - r - 20, cx + r + 20, cy + r + 20)), lit(metal, (cx - r - 20, cy - r - 20, cx + r + 20, cy + r + 20)), 8)
        for k in range(6 if tier == 2 else 4):                                                     # prongs
            a = k / (6 if tier == 2 else 4) * math.tau + 0.4
            px, py = cx + math.cos(a) * (r + 12), cy + math.sin(a) * (r + 12)
            part(cv, ell((px - 9, py - 9, px + 9, py + 9)), lit(metal, (px - 9, py - 9, px + 9, py + 9)), 3)
        part(cv, ell((cx - r, cy - r, cx + r, cy + r)), lit(gc, (cx - r, cy - r, cx + r, cy + r), 0.6), 6)
        cv.over(np.minimum(255, np.array(gc) * 1.6 + 60), poly([(cx - r * 0.5, cy - r * 0.2), (cx - r * 0.1, cy - r * 0.6), (cx + r * 0.1, cy - r * 0.1)]) * 0.7)
        shine(cv, ell((cx - r * 0.55, cy - r * 0.6, cx - r * 0.15, cy - r * 0.2)), 0.85)
    return cv

# ------------------------------------------------------------------ amulets
def amulets(tier):
    cv = Canvas()
    chain = [(120, 60, 40), (200, 206, 216), (232, 186, 70)][tier]
    pts = [(120, 40), (150, 140), (200, 220), (256, 250), (312, 220), (362, 140), (392, 40)]
    if tier == 0:
        cv.over(INK, dilate(line(pts, 10), 5)); cv.over((150, 100, 60), line(pts, 10))
        for p in pts[1:-1:2]: part(cv, ell((p[0] - 18, p[1] - 18, p[0] + 18, p[1] + 18)), lit((180, 120, 70), (p[0] - 18, p[1] - 18, p[0] + 18, p[1] + 18)), 6)
        tooth = poly([(220, 250), (292, 250), (282, 300), (256, 470), (234, 310)])
        part(cv, tooth, lit((236, 226, 196), (220, 250, 292, 470), 0.5))
        part(cv, rrect((216, 236, 296, 268), 10), lit((120, 80, 50), (216, 236, 296, 268)), 6)
        cv.over((150, 130, 100), line([(246, 300), (256, 420)], 4) * 0.6)
    else:
        for i in range(36):                                                                       # chain links
            t = i / 35; k = t * (len(pts) - 1); j = min(int(k), len(pts) - 2); f = k - j
            x = pts[j][0] * (1 - f) + pts[j + 1][0] * f; y = pts[j][1] * (1 - f) + pts[j + 1][1] * f
            lk = ring((x - 11, y - 8, x + 11, y + 8) if i % 2 else (x - 8, y - 11, x + 8, y + 11), 5)
            cv.over(INK, dilate(lk, 3)); cv.over(lit(chain, (x - 11, y - 11, x + 11, y + 11)), lk)
        if tier == 1:
            cx, cy, r = 256, 350, 82
            part(cv, ell((cx - r, cy - r, cx + r, cy + r)), lit(chain, (cx - r, cy - r, cx + r, cy + r), 0.6))
            part(cv, ell((cx - 18, cy - r - 30, cx + 18, cy - r + 6)), lit(chain, (cx - 18, cy - r - 30, cx + 18, cy - r + 6)), 6)
            g = 50; part(cv, ell((cx - g, cy - g, cx + g, cy + g)), lit((50, 120, 230), (cx - g, cy - g, cx + g, cy + g), 0.6), 6)
            shine(cv, ell((cx - 30, cy - 34, cx - 6, cy - 12)), 0.85)
        else:
            cx, cy = 256, 350
            body = poly([(cx, cy - 120), (cx + 96, cy - 30), (cx + 60, cy + 90), (cx, cy + 130), (cx - 60, cy + 90), (cx - 96, cy - 30)])
            part(cv, body, lit(chain, (cx - 96, cy - 120, cx + 96, cy + 130), 0.55))
            for a in range(6):
                ang = a / 6 * math.tau; px, py = cx + math.cos(ang) * 70, cy + 4 + math.sin(ang) * 80
                part(cv, ell((px - 11, py - 11, px + 11, py + 11)), lit((240, 230, 200), (px - 11, py - 11, px + 11, py + 11)), 3)
            glow(cv, cx, cy + 4, 110, (90, 255, 140), 0.55)
            g = 48; gem = poly([(cx, cy - g - 14), (cx + g, cy), (cx, cy + g + 20), (cx - g, cy)])
            part(cv, gem, lit((60, 210, 110), (cx - g, cy - g, cx + g, cy + g), 0.6), 6)
            cv.over((220, 255, 220), poly([(cx, cy - g - 6), (cx + 18, cy - 6), (cx, cy + 4), (cx - 10, cy - 10)]) * 0.6)
    return cv

DRAW = [sword, bow, helm, armor, gloves, boots, rings, amulets]
NAMES = ["sword", "bow", "helm", "armor", "gloves", "boots", "ring", "amulet"]
if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    sheet = Image.new("RGBA", (128 * 3 + 40, 128 * 8 + 90), (34, 30, 40, 255))
    for s, fn in enumerate(DRAW):
        for t in range(3):
            im = fn(t).fit(0.92).image(128)
            im.save(os.path.join(OUT, f"{NAMES[s]}_{t}.png"))
            sheet.alpha_composite(im, (10 + t * 138, 10 + s * 138))
    if len(sys.argv) > 1: sheet.save(sys.argv[1])
    print("icons written to", os.path.normpath(OUT))
