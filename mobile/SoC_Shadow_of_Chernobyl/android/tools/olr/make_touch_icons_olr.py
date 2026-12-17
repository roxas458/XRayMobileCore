# Значки контекстных кнопок Oblivion Lost Remake: гудок, заправка, аккумулятор, толчок машины, «потушить костёр», предмет в руки.
# Стиль как у прочих (светло-серые плоские знаки 200,200,203 на прозрачном, 256x256, DDS BGRA без сжатия).
# Запуск: python mk_icons_olr.py <папка_вывода> <исходный_dds_для_заголовка>
import math, sys
from PIL import Image, ImageDraw

S = 1024
C = (200, 200, 203, 255)
W = 64
OUT = sys.argv[1]
HDR = open(sys.argv[2], "rb").read(128)


def canvas():
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def line(d, pts, w=W):
    d.line(pts, fill=C, width=w, joint="curve")
    for p in (pts[0], pts[-1]):
        d.ellipse([p[0] - w / 2, p[1] - w / 2, p[0] + w / 2, p[1] + w / 2], fill=C)


def arc(d, box, a0, a1, w=W):
    d.arc(box, a0, a1, fill=C, width=w)


def horn():
    im, d = canvas()
    d.polygon([(150, 420), (310, 420), (540, 250), (540, 774), (310, 604), (150, 604)], outline=C, fill=None, width=W)
    d.rounded_rectangle([100, 400, 230, 624], radius=40, fill=C)
    for r in (150, 270):
        arc(d, [580 - r + 60, 512 - r, 580 + r + 60, 512 + r], -40, 40)
    return im


def refuel():
    im, d = canvas()
    d.rounded_rectangle([250, 280, 700, 880], radius=70, outline=C, width=W)
    d.rounded_rectangle([250, 280, 700, 400], radius=0, outline=C, width=W - 20)
    line(d, [(700, 360), (840, 360), (840, 230)], W - 8)       # носик
    d.rounded_rectangle([780, 160, 900, 260], radius=30, fill=C)
    d.rounded_rectangle([330, 150, 540, 280], radius=50, outline=C, width=W - 14)  # ручка
    # капля
    cx, cy = 475, 640
    d.polygon([(cx, cy - 140), (cx - 95, cy + 20), (cx + 95, cy + 20)], fill=C)
    d.ellipse([cx - 95, cy - 55, cx + 95, cy + 135], fill=C)
    return im


def battery():
    im, d = canvas()
    d.rounded_rectangle([140, 300, 884, 780], radius=70, outline=C, width=W)
    d.rounded_rectangle([280, 210, 400, 300], radius=20, fill=C)
    d.rounded_rectangle([624, 210, 744, 300], radius=20, fill=C)
    d.polygon([(560, 360), (400, 560), (500, 560), (450, 720), (630, 500), (520, 500)], fill=C)
    return im


def push():
    im, d = canvas()
    # машина сбоку
    d.rounded_rectangle([420, 440, 940, 640], radius=60, outline=C, width=W - 8)
    d.polygon([(520, 440), (600, 330), (820, 330), (880, 440)], outline=C, width=W - 14)
    for x in (560, 820):
        d.ellipse([x - 85, 580, x + 85, 750], fill=(0, 0, 0, 0), outline=C, width=W - 8)
    # стрелка толчка
    line(d, [(90, 540), (330, 540)], W)
    d.polygon([(330, 440), (330, 640), (430, 540)], fill=C)
    return im


def extinguish():
    im, d = canvas()
    # пламя
    flame = [(512, 150), (700, 380), (760, 560), (690, 740), (512, 830), (334, 740), (264, 560), (340, 420), (400, 500), (420, 380)]
    d.line(flame + [flame[0]], fill=C, width=W - 6, joint="curve")
    d.polygon([(512, 520), (590, 640), (512, 740), (434, 640)], fill=C)
    # капли сверху
    for x, y in ((170, 250), (850, 230)):
        d.polygon([(x, y - 90), (x - 55, y + 10), (x + 55, y + 10)], fill=C)
        d.ellipse([x - 55, y - 35, x + 55, y + 75], fill=C)
    return im


def hand():
    im, d = canvas()
    d.rounded_rectangle([250, 480, 700, 860], radius=110, outline=C, width=W)
    for i, x in enumerate((280, 400, 520, 640)):
        top = 200 + (0 if i in (1, 2) else 50)
        d.rounded_rectangle([x - 40, top, x + 40, 520], radius=40, outline=C, width=W - 18)
    d.rounded_rectangle([660, 540, 860, 640], radius=50, outline=C, width=W - 18)
    d.rectangle([420, 640, 560, 760], fill=C)     # предмет в ладони
    return im


ICONS = {"olr_horn": horn, "olr_refuel": refuel, "olr_battery": battery, "olr_push": push, "olr_extinguish": extinguish,
         "olr_hand": hand}


def save_dds(im, path):
    im = im.resize((256, 256), Image.LANCZOS)
    r, g, b, a = im.split()
    open(path, "wb").write(HDR + Image.merge("RGBA", (b, g, r, a)).tobytes())


if __name__ == "__main__":
    sheet = Image.new("RGBA", (256 * len(ICONS), 256), (60, 60, 66, 255))
    for i, (name, f) in enumerate(ICONS.items()):
        im = f()
        save_dds(im, f"{OUT}/ui_touch_ic_{name}.dds")
        sheet.alpha_composite(im.resize((256, 256), Image.LANCZOS), (i * 256, 0))
    sheet.save(f"{OUT}/preview_olr.png")
    print("ok")
