#!/usr/bin/env python3
"""Convert the pictures in resources/ into RGB565 sprites for the firmware.

Usage (from the transitInfo folder):  python3 tools/make_sprites.py [--preview out.png]

Writes src/sprites.h with every image the firmware draws:
  - pictures from resources/ (train, railway, 영통 sign, buses, bus stop),
    cleaned up (stray background pixels and the watermark sparkle are removed
    by keeping only the large opaque blobs), cropped and scaled,
  - a green bus made from the blue one (hue shift),
  - a pixel-art road strip drawn here (there is no road picture),
  - Korean text labels rendered with Noto Sans CJK KR (the display has no
    Korean font).
Pixels are RGB565; SPRITE_TRANSPARENT marks see-through pixels.
--preview writes mock-ups of the train screen (out.png) and the bus scene
(out_bus.png). Needs only Pillow.
"""
import colorsys
import os
import sys
from collections import deque

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
RES = os.path.join(ROOT, "resources")
OUT = os.path.join(ROOT, "src", "sprites.h")

TRANSPARENT = 0xF81F  # magenta; opaque pixels that hit it are nudged

# name, file, target size (w or h; the other follows the aspect; "pixel": scale as pixel art), source crop (or None)
SPRITES = [
    # Train faces right (cab on the right).
    ("train", "train_suinbundang_dot.webp", {"w": 228}, None),
    # 16-bit style rails, sleepers and ballast (whole strip; ~2 screen px per art pixel).
    ("railway", "train_railway_dot.png", {"w": 320, "pixel": True}, None),
    # 16-bit style 수인분당선 sign (← 왕십리 방면 / 인천 방면 →, ● 영통).
    ("station", "train_stop_dot.png", {"h": 96, "pixel": True}, None),
    # Buses face right (front door on the right).
    ("bus_red", "7nnn_bus.webp", {"w": 150}, None),
    ("bus_blue", "suwon_bus.webp", {"w": 150}, None),
    # 16-bit style bus stop sign on a pole.
    ("bus_stop", "bus_stop_dot.png", {"h": 72, "pixel": True}, None),
]
ROAD_H = 14  # generated road strip: 320 x ROAD_H

# Korean text labels for the bus screen, opaque on black. name -> text
KR_FONT = ("/usr/share/fonts/opentype/noto/NotoSansCJK-Medium.ttc", 1)  # file, face index (KR)
LABEL_SIZE = 14
LABEL_COLOR = (200, 200, 200)  # light grey
LABELS = [
    ("lbl_worldcup", "← 수원월드컵경기장"),
    ("lbl_sports", "수원종합운동장 →"),
]
# Bus stop name + number, drawn above the bus stop sign (smaller, white).
STOP_LABEL_SIZE = 12
STOP_LABELS = [
    ("lbl_stop0", "극동풍림 04129"),  # 7000, 720-1
    ("lbl_stop1", "신원미주 04120"),  # 310, 7-2, 900
]


def clean(im, min_share=0.02):
    """Binary alpha, then drop opaque blobs smaller than min_share of the biggest.

    How: each pixel becomes fully opaque or fully see-through. On a 1/4-size
    copy, a flood fill groups touching opaque pixels into blobs and counts
    them. Blobs much smaller than the biggest (stray pixels, the watermark
    sparkle) are made see-through; the rest keep their pixels.
    """
    im = im.convert("RGBA")
    a = im.getchannel("A").point(lambda v: 255 if v >= 160 else 0)
    # Find blobs on a 1/4-size mask to keep the pure-Python flood fill fast.
    s = 4
    sw, sh = im.width // s, im.height // s
    small = a.resize((sw, sh), Image.BOX).point(lambda v: 1 if v >= 64 else 0)
    px = small.load()
    label = [[0] * sw for _ in range(sh)]
    sizes = {}
    n = 0
    for y in range(sh):
        for x in range(sw):
            if px[x, y] and not label[y][x]:
                n += 1
                q = deque([(x, y)])
                label[y][x] = n
                cnt = 0
                while q:
                    cx, cy = q.popleft()
                    cnt += 1
                    for nx, ny in ((cx + 1, cy), (cx - 1, cy), (cx, cy + 1), (cx, cy - 1)):
                        if 0 <= nx < sw and 0 <= ny < sh and px[nx, ny] and not label[ny][nx]:
                            label[ny][nx] = n
                            q.append((nx, ny))
                sizes[n] = cnt
    if not sizes:
        return im
    biggest = max(sizes.values())
    keep = {k for k, v in sizes.items() if v >= biggest * min_share}
    mask = Image.new("L", (sw, sh), 0)
    mp = mask.load()
    for y in range(sh):
        for x in range(sw):
            if label[y][x] in keep:
                mp[x, y] = 255
    mask = mask.resize(im.size, Image.NEAREST)
    # Grow the kept area by one small cell so blob edges aren't clipped.
    from PIL import ImageFilter
    mask = mask.filter(ImageFilter.MaxFilter(2 * s + 1))
    out = Image.new("RGBA", im.size, (0, 0, 0, 0))
    a = Image.composite(a, Image.new("L", im.size, 0), mask)
    out.paste(im.convert("RGB"), (0, 0), a)
    out.putalpha(a)
    return out


def build(name, file, size, crop):
    """Load one picture from resources/ and make it screen-sized.

    How: optional crop of the source, clean() it, crop to the opaque area,
    then scale to the target width or height (the other side keeps the
    aspect). Colors are scaled smoothly; transparency is scaled then made
    on/off again, so edges stay sharp.
    """
    im = Image.open(os.path.join(RES, file))
    if crop:
        im = im.crop(crop)
    im = clean(im)
    im = im.crop(im.getchannel("A").getbbox())
    w, h = im.size
    if "w" in size:
        nw, nh = size["w"], round(h * size["w"] / w)
    else:
        nw, nh = round(w * size["h"] / h), size["h"]
    # Pixel art ("pixel"): plain area averaging keeps the blocky edges sharp;
    # LANCZOS would add halos around each art pixel.
    rgb = im.convert("RGB").resize((nw, nh), Image.BOX if size.get("pixel") else Image.LANCZOS)
    alpha = im.getchannel("A").resize((nw, nh), Image.BOX).point(lambda v: 255 if v >= 128 else 0)
    out = Image.new("RGBA", (nw, nh))
    out.paste(rgb)
    out.putalpha(alpha)
    return out


def rgb565(r, g, b):
    """24-bit color -> the display's 16-bit format (5 bits red, 6 green, 5 blue).

    A color that would equal the transparency key is moved one step, so it
    stays visible.
    """
    v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    return v - 1 if v == TRANSPARENT else v


def to_c(name, im):
    """One image -> C code: width and height constants plus a pixel array.

    How: every pixel becomes an RGB565 number (see-through ones become
    TRANSPARENT), written row by row; PROGMEM keeps the array in flash.
    """
    w, h = im.size
    vals = []
    for r, g, b, a in im.getdata():
        vals.append(TRANSPARENT if a == 0 else rgb565(r, g, b))
    lines = []
    for i in range(0, len(vals), 16):
        lines.append("  " + ",".join(f"0x{v:04X}" for v in vals[i:i + 16]) + ",")
    up = name.upper()
    return (f"constexpr int SPR_{up}_W = {w};\nconstexpr int SPR_{up}_H = {h};\n"
            f"static const uint16_t SPR_{up}[{w * h}] PROGMEM = {{\n" + "\n".join(lines) + "\n};\n")


def to_green(im):
    """Blue bus -> green bus: rotate blue hues (180-260 deg) to green, keep the rest."""
    out = im.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = px[x, y]
            if not a:
                continue
            h, l, sat = colorsys.rgb_to_hls(r / 255, g / 255, b / 255)
            if 0.5 <= h <= 0.72 and sat > 0.25:  # blue-ish and not grey
                h = 0.36  # green
                r, g, b = (round(c * 255) for c in colorsys.hls_to_rgb(h, l, sat))
                px[x, y] = (r, g, b, a)
    return out


def make_road(w=320, h=ROAD_H):
    """Side view of a road: light curb on top, dark asphalt, a dashed lane line."""
    im = Image.new("RGBA", (w, h), (64, 64, 70, 255))
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, w - 1, 1], fill=(150, 150, 156, 255))  # curb
    for x in range(0, w, 16):                                  # lane dashes
        d.rectangle([x, h // 2 + 1, x + 7, h // 2 + 2], fill=(220, 220, 220, 255))
    return im


def render_label(text, size=LABEL_SIZE, color=LABEL_COLOR):
    """Text -> opaque image on black, cropped to the text (1 px margin).

    How: measures the text's box in the Korean font, makes a black image that
    size, and writes the text into it (smooth edges blend into the black).
    """
    font = ImageFont.truetype(KR_FONT[0], size, index=KR_FONT[1])
    l, t, r, b = font.getbbox(text)
    im = Image.new("RGBA", (r - l + 2, b - t + 2), (0, 0, 0, 255))
    ImageDraw.Draw(im).text((1 - l, 1 - t), text, font=font, fill=color + (255,))
    return im


def main():
    """Build every image and write src/sprites.h (and previews if asked).

    How: loads the pictures in SPRITES, adds the green bus, road and Korean
    labels, turns each into C with to_c(), and writes them into one header.
    """
    imgs = {name: build(name, f, sz, cr) for name, f, sz, cr in SPRITES}
    imgs["bus_green"] = to_green(imgs["bus_blue"])
    imgs["road"] = make_road()
    for name, text in LABELS:
        imgs[name] = render_label(text)
    for name, text in STOP_LABELS:
        imgs[name] = render_label(text, STOP_LABEL_SIZE, (255, 255, 255))
    parts = [
        "// Generated by tools/make_sprites.py from resources/. Do not edit.\n",
        "#pragma once\n#include <Arduino.h>\n\nnamespace transitInfo {\n\n",
        f"constexpr uint16_t SPRITE_TRANSPARENT = 0x{TRANSPARENT:04X};\n\n",
    ]
    for name, im in imgs.items():
        parts.append(to_c(name, im) + "\n")
    parts.append("}  // namespace transitInfo\n")
    with open(OUT, "w") as f:
        f.write("".join(parts))
    for name, im in imgs.items():
        print(f"{name}: {im.size[0]}x{im.size[1]}")
    print("wrote", os.path.relpath(OUT, ROOT))

    if "--preview" in sys.argv:
        dst = sys.argv[sys.argv.index("--preview") + 1]
        preview(imgs, dst)
        preview_bus(imgs, dst.replace(".png", "_bus.png"))


def preview(imgs, dst):
    """Mock of the train screen at 320x240 (both directions), scaled x3."""
    # Keep these in sync with the train layout in src/main.cpp.
    W, H = 320, 240
    rail_y = H - imgs["railway"].height - 2
    train_y = rail_y + 20 - imgs["train"].height
    station_y = rail_y + 9 - imgs["station"].height
    frames = []
    for flipped in (True, False):
        c = Image.new("RGBA", (W, H), (0, 0, 0, 255))
        t = imgs["train"].transpose(Image.FLIP_LEFT_RIGHT) if flipped else imgs["train"]
        cx = W * 2 // 3 if flipped else W // 3
        x = min(max(cx - t.width // 2, 0), W - t.width)  # keep it fully on screen
        head = x if flipped else x + t.width  # the cab end of the train
        station_x = min(max(head - imgs["station"].width // 2, 0), W - imgs["station"].width)
        c.alpha_composite(imgs["station"], (station_x, station_y))
        c.alpha_composite(imgs["railway"], (0, rail_y))
        c.alpha_composite(t, (x, train_y))
        frames.append(c)
    sheet = Image.new("RGBA", (W * 2 + 8, H), (60, 60, 60, 255))
    sheet.paste(frames[0], (0, 0))
    sheet.paste(frames[1], (W + 8, 0))
    sheet.resize((sheet.width * 3, sheet.height * 3), Image.NEAREST).save(dst)
    print("preview", dst)


def preview_bus(imgs, dst):
    """Mock of the bus scene (bottom of the bus screen), one per bus color, x3."""
    # Keep these in sync with the bus layout in src/main.cpp.
    W, H = 320, 240
    bottom = H - imgs["lbl_worldcup"].height - 4
    road_y = bottom - imgs["road"].height
    bus_y = road_y + 8 - imgs["bus_red"].height
    stop_y = road_y + 4 - imgs["bus_stop"].height
    top = stop_y - imgs["lbl_stop0"].height - 1
    frames = []
    for name in ("bus_red", "bus_blue", "bus_green"):
        c = Image.new("RGBA", (W, H - top), (0, 0, 0, 255))
        b = imgs[name]
        x = W * 2 // 3 - b.width // 2
        head = x + b.width
        stop_x = min(max(head - imgs["bus_stop"].width // 2, 0), W - imgs["bus_stop"].width)
        c.alpha_composite(imgs["bus_stop"], (stop_x, stop_y - top))
        lbl = imgs["lbl_stop0" if name == "bus_red" else "lbl_stop1"]
        lx = min(max(stop_x + imgs["bus_stop"].width // 2 - lbl.width // 2, 0), W - lbl.width)
        c.alpha_composite(lbl, (lx, stop_y - lbl.height - 1 - top))
        c.alpha_composite(imgs["road"], (0, road_y - top))
        c.alpha_composite(b, (x, bus_y - top))
        c.alpha_composite(imgs["lbl_worldcup"], (4, bottom + 2 - top))
        c.alpha_composite(imgs["lbl_sports"], (W - 4 - imgs["lbl_sports"].width, bottom + 2 - top))
        frames.append(c)
    fh = H - top
    sheet = Image.new("RGBA", (W, fh * 3 + 16), (60, 60, 60, 255))
    for i, f in enumerate(frames):
        sheet.paste(f, (0, i * (fh + 8)))
    sheet.resize((sheet.width * 3, sheet.height * 3), Image.NEAREST).save(dst)
    print("preview", dst)


if __name__ == "__main__":
    main()
