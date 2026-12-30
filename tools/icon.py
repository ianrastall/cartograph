"""Draws app/AppIcon.ico: a gold compass star over a globe on dark blue. Needs Pillow.
Usage: python tools/icon.py [preview.png]"""
import math, os, sys
from PIL import Image, ImageDraw

NAVY, SEA, LINE, GOLD, PALE, SHADE = '#0c2331', '#1a4658', '#5f97a4', '#ffc36e', '#fff1cf', '#d9913a'

def draw(size):
    k = 8                                       # drawn larger, then reduced
    n = size * k
    im = Image.new('RGBA', (n, n))
    d = ImageDraw.Draw(im)
    small = size <= 24
    d.rounded_rectangle((0, 0, n - 1, n - 1), n * .2, fill=NAVY)
    c, r = n / 2, n * (.44 if small else .4)
    d.ellipse((c - r, c - r, c + r, c + r), fill=SEA)
    if size >= 32:                              # the grid of the globe would be mud on a small one
        w = max(1, round(n * .012))
        for f in (.36, .78):
            d.ellipse((c - r * f, c - r, c + r * f, c + r), outline=LINE, width=w)
        for f in (-.5, 0, .5):
            half = r * math.sqrt(1 - f * f)
            d.line((c - half, c + r * f, c + half, c + r * f), fill=LINE, width=w)
        d.ellipse((c - r, c - r, c + r, c + r), outline=GOLD, width=round(n * .025))
    # Each point of the star is light on one side and shaded on the other.
    inner = r * (.24 if small else .19)
    def point(angle, length, near):
        tip = (c + math.sin(angle) * length, c - math.cos(angle) * length)
        for side, color in ((-1, PALE if not small else GOLD), (1, SHADE if not small else GOLD)):
            a = angle + side * math.pi / 4
            d.polygon([(c, c), tip, (c + math.sin(a) * near, c - math.cos(a) * near)], fill=color)
    if size >= 32:
        for i in range(4): point(math.pi / 4 + i * math.pi / 2, r * .52, inner * .9)
    for i in range(4): point(i * math.pi / 2, r * (.98 if small else .9), inner * 1.25)
    return im.resize((size, size), Image.LANCZOS)

sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
images = [draw(s) for s in sizes]
here = os.path.dirname(os.path.abspath(__file__))
images[-1].save(os.path.join(here, '..', 'app', 'AppIcon.ico'), sizes=[(s, s) for s in sizes], append_images=images[:-1])
if len(sys.argv) > 1:
    sheet = Image.new('RGB', (sum(sizes) + 10 * len(sizes) + 10, 276), '#808890')
    x = 10
    for im in images:
        sheet.paste(im, (x, 10), im)
        x += im.width + 10
    sheet.save(sys.argv[1])
