"""Draws app.ico: a pink comet streaking past a blue planet on navy (solid colours, the game's own).

    python make_icon.py
"""
import pathlib
from PIL import Image, ImageDraw

here = pathlib.Path(__file__).resolve().parent
S = 1024
img = Image.new('RGBA', (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
d.rounded_rectangle((0, 0, S - 1, S - 1), radius=180, fill=(0x00, 0x17, 0x25, 255))
# the planet, bottom right, with a ring band
d.ellipse((430, 430, 930, 930), fill=(0x00, 0x7a, 0xb7, 255))
d.ellipse((500, 470, 880, 640), fill=(0x34, 0xa9, 0xe3, 255))
d.ellipse((430, 430, 930, 930), outline=(0x34, 0xa9, 0xe3, 255), width=18)
# the comet: a tapering tail from the top left, a head, a white core
head = (330, 330)
d.polygon([(70, 70), (head[0] - 70, head[1] + 40), (head[0] + 40, head[1] - 70)], fill=(0xf0, 0x88, 0xe9, 255))
d.polygon([(120, 120), (head[0] - 40, head[1] + 20), (head[0] + 20, head[1] - 40)], fill=(0xff, 0xff, 0xff, 255))
d.ellipse((head[0] - 95, head[1] - 95, head[0] + 95, head[1] + 95), fill=(0xf0, 0x88, 0xe9, 255))
d.ellipse((head[0] - 45, head[1] - 45, head[0] + 45, head[1] + 45), fill=(0xff, 0xff, 0xff, 255))
img.save(here / 'app.ico', sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
img.resize((256, 256), Image.LANCZOS).save(here / 'icon.png')
print('made app.ico')
