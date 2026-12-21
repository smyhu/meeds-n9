# MeeDS icon (Synology NAS file browser). Project style: dark N9 background with
# gloss arc, pictogram 231,255,205, soft glow, N9 squircle mask.
# Variants: a = NAS box with two drive bays, b = folder with a NAS box,
#           c = three stacked drives with lights.
# Usage: python3 meeds-icon.py background80.png n9mask80.png outdir
from PIL import Image, ImageDraw, ImageFilter
import sys, os
K = 8; W = 80 * K
LIGHT = (231, 255, 205); GLOW = (120, 170, 100)
base = Image.open(sys.argv[1]).convert('RGBA'); mask = Image.open(sys.argv[2]).convert('L'); out = sys.argv[3]

def R(d, box, r, fill):
    d.rounded_rectangle([v * K for v in box], radius=r * K, fill=fill)

def nas_box(d, x0, y0, w, h):
    # body with two bays (cut out) and two lights at the top
    R(d, (x0, y0, x0 + w, y0 + h), 3.2, 255)
    bw = (w - 3 * 3.2) / 2.0
    for i in range(2):
        bx = x0 + 3.2 + i * (bw + 3.2)
        R(d, (bx, y0 + 9, bx + bw, y0 + h - 3.2), 1.6, 0)
        # drive handle line inside the bay
        R(d, (bx + bw * 0.25, y0 + h - 9, bx + bw * 0.75, y0 + h - 7.4), 0.8, 255)
    for i in range(2):
        cx = x0 + 6 + i * 5.5; cy = y0 + 4.8
        d.ellipse([(cx - 1.5) * K, (cy - 1.5) * K, (cx + 1.5) * K, (cy + 1.5) * K], fill=0)

def pictogram(v):
    m = Image.new('L', (W, W), 0); d = ImageDraw.Draw(m)
    if v == 'a':
        nas_box(d, 24, 17, 32, 46)
    elif v == 'b':
        # folder (outline) with a small NAS in front, lower right
        R(d, (13, 22, 36, 32), 2.4, 255)
        R(d, (13, 27, 61, 60), 3.2, 255)
        R(d, (16.2, 30.2, 57.8, 56.8), 1.6, 0)
        R(d, (40, 36, 68, 66), 3.4, 0)          # gap around the box
        nas_box(d, 42.5, 38.5, 23, 25)
    else:
        for i in range(3):
            y = 19 + i * 15
            R(d, (17, y, 63, y + 12), 2.8, 255)
            for j in range(2):
                cx = 23 + j * 5.5; cy = y + 6
                d.ellipse([(cx - 1.6) * K, (cy - 1.6) * K, (cx + 1.6) * K, (cy + 1.6) * K], fill=0)
            R(d, (40, y + 4.8, 58, y + 7.2), 1.2, 0)
    return m

def make(v):
    img = base.resize((W, W), Image.BICUBIC)
    m = pictogram(v)
    gl = m.filter(ImageFilter.GaussianBlur(K * 1.6)).point(lambda x: int(x * .55))
    img = Image.composite(Image.new('RGBA', (W, W), GLOW + (255,)), img, gl)
    img = Image.composite(Image.new('RGBA', (W, W), LIGHT + (255,)), img, m)
    s = img.resize((80, 80), Image.LANCZOS); s.putalpha(mask); return s

icons = {}
for v in 'abc':
    icons[v] = make(v)
    icons[v].save(os.path.join(out, 'meeds80-%s.png' % v))
icons['a'].save(os.path.join(out, 'meeds80.png'))
sheet = Image.new('RGBA', (3 * 220 + 20, 330), (0, 0, 0, 255)); d = ImageDraw.Draw(sheet)
for i, v in enumerate('abc'):
    sheet.alpha_composite(icons[v].resize((200, 200), Image.LANCZOS), (20 + i * 220, 20))
    sheet.alpha_composite(icons[v], (80 + i * 220, 230))
    d.text((20 + i * 220, 312), v.upper(), fill=(200, 200, 200))
sheet.save(os.path.join(out, 'meeds-icon-preview.png'))
