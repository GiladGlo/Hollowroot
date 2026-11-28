#!/usr/bin/env python3
"""Pack painted animation strips (e.g. from ChatGPT) into a Hollowroot sprite sheet.

Usage:  python tools/pack_sprites.py player        (also: wolf0, wolf1, wolf2)

Input : art/<name>/<anim>.png   one horizontal strip per animation, same frame count and order as
                                assets/pose_refs/strips/<name>_<anim>.png (transparent or flat-colour background)
Output: assets/sprites/<name>.png + <name>.anim   (loaded by the game; F3 in-game toggles sprites vs 3D)

Each painted frame is aligned to its pose-reference frame (same bounding-box bottom and centre), and all
frames share one scale taken from the idle animation, so the character never "swims" between frames.
Animations without painted art are filled from the pose reference, so you can paint one strip at a time.
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAGIC = (255, 0, 254)


def parse_anim(path):
    meta = {"anims": []}
    for line in open(path, encoding="utf-8"):
        p = line.split()
        if not p or p[0].startswith("#"):
            continue
        if p[0] == "cell":
            meta["cell"] = (int(p[1]), int(p[2]))
        elif p[0] == "pivot":
            meta["pivot"] = (int(p[1]), int(p[2]))
        elif p[0] == "upp":
            meta["upp"] = float(p[1])
        elif p[0] == "anim":
            meta["anims"].append((p[1], int(p[2]), int(p[3]), float(p[4])))
    return meta


def remove_background(im):
    """Keep real transparency; otherwise flood-fill the flat background from the borders."""
    im = im.convert("RGBA")
    a = im.getchannel("A")
    if a.getextrema()[0] < 200:            # already has transparent pixels
        return im
    rgb = im.convert("RGB")
    w, h = rgb.size
    seeds = [(0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1), (w // 2, 0), (w // 2, h - 1), (0, h // 2), (w - 1, h // 2)]
    for s in seeds:
        if rgb.getpixel(s) != MAGIC:
            ImageDraw.floodfill(rgb, s, MAGIC, thresh=48)
    px_rgb, alpha = rgb.load(), Image.new("L", (w, h), 255)
    pa = alpha.load()
    for y in range(h):
        for x in range(w):
            if px_rgb[x, y] == MAGIC:
                pa[x, y] = 0
    alpha = alpha.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.GaussianBlur(0.6))   # trim halo, soften edge
    out = im.copy()
    out.putalpha(alpha)
    return out


def frames_of(strip, n):
    w = strip.width / n
    return [strip.crop((round(i * w), 0, round((i + 1) * w), strip.height)) for i in range(n)]


def alpha_bbox(im, thresh=40):
    return im.getchannel("A").point(lambda v: 255 if v > thresh else 0).getbbox()


def main(name):
    ref_anim = os.path.join(ROOT, "assets", "pose_refs", name + ".anim")
    ref_png = os.path.join(ROOT, "assets", "pose_refs", name + ".png")
    if not os.path.exists(ref_anim):
        sys.exit(f"no pose reference for '{name}' ({ref_anim}); run Hollowroot --bake first")
    meta = parse_anim(ref_anim)
    cw, ch = meta["cell"]
    ref_sheet = Image.open(ref_png).convert("RGBA")
    max_frames = max(a[2] for a in meta["anims"])
    sheet = Image.new("RGBA", (cw * max_frames, ch * len(meta["anims"])), (0, 0, 0, 0))

    art_dir = os.path.join(ROOT, "art", name)
    painted = {}
    for anim, row, n, fps in meta["anims"]:
        path = os.path.join(art_dir, anim + ".png")
        if os.path.exists(path):
            painted[anim] = frames_of(remove_background(Image.open(path)), n)

    # one uniform scale for the whole character, from idle (or the first painted animation)
    key = "idle" if "idle" in painted else (next(iter(painted)) if painted else None)
    scale = 1.0
    if key:
        row = next(a[1] for a in meta["anims"] if a[0] == key)
        ref_box = alpha_bbox(ref_sheet.crop((0, row * ch, cw, (row + 1) * ch)))
        art_box = alpha_bbox(painted[key][0])
        if ref_box and art_box:
            scale = (ref_box[3] - ref_box[1]) / (art_box[3] - art_box[1])

    for anim, row, n, fps in meta["anims"]:
        for f in range(n):
            ref = ref_sheet.crop((f * cw, row * ch, (f + 1) * cw, (row + 1) * ch))
            cell = ref
            if anim in painted:
                art = painted[anim][f]
                ab, rb = alpha_bbox(art), alpha_bbox(ref)
                if ab and rb:
                    crop = art.crop(ab)
                    crop = crop.resize((max(1, round(crop.width * scale)), max(1, round(crop.height * scale))), Image.LANCZOS)
                    cx = (rb[0] + rb[2]) / 2
                    cell = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))
                    cell.paste(crop, (round(cx - crop.width / 2), rb[3] - crop.height), crop)
            sheet.paste(cell, (f * cw, row * ch))
        print(f"  {anim:8s} {'painted' if anim in painted else 'pose ref (not painted yet)'}")

    out_dir = os.path.join(ROOT, "assets", "sprites")
    os.makedirs(out_dir, exist_ok=True)
    sheet.save(os.path.join(out_dir, name + ".png"))
    with open(ref_anim, encoding="utf-8") as src, open(os.path.join(out_dir, name + ".anim"), "w", encoding="utf-8") as dst:
        dst.write(src.read())
    print(f"wrote assets/sprites/{name}.png  (scale {scale:.3f}, {len(painted)}/{len(meta['anims'])} animations painted)")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
