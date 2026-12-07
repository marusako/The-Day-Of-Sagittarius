"""assets/app.ico（元の絵）から、alpha 用・beta 用のアイコン（右下に α / β のバッジ）を作る。

使い方: python3 tools/make_icons.py   （Pillow が必要。DejaVu Sans Bold を使う）
できるもの: assets/app-alpha.ico、assets/app-beta.ico（CMake が版のチャンネルに合わせて選ぶ）
"""
from PIL import Image, ImageDraw, ImageFont

FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
SIZES = [(16, 16), (32, 32), (48, 48), (256, 256)]


def badge(base, ch, color):
    im = base.copy()
    d = ImageDraw.Draw(im)
    r = 66  # バッジの半径（256px の絵に対して。以前は 92）
    cx = cy = 256 - r - 4
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=color, outline=(255, 255, 255, 255), width=8)
    f = ImageFont.truetype(FONT, 94)
    bb = d.textbbox((0, 0), ch, font=f)
    w, h = bb[2] - bb[0], bb[3] - bb[1]
    d.text((cx - w / 2 - bb[0], cy - h / 2 - bb[1]), ch, font=f, fill=(255, 255, 255, 255))
    return im


def main():
    base = Image.open("assets/app.ico")
    base.size = (256, 256)
    base = base.copy().convert("RGBA")
    badge(base, "α", (200, 50, 40, 255)).save("assets/app-alpha.ico", sizes=SIZES)
    badge(base, "β", (30, 110, 200, 255)).save("assets/app-beta.ico", sizes=SIZES)


if __name__ == "__main__":
    main()
