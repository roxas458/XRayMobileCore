"""Original, uncompressed mobile UI fallbacks; never overwrite usable assets."""
import math
import os
import re
import struct
from pathlib import Path

# Small original bitmap alphabet; every missing action gets a readable label.
FONT = {
    'A': ('01110','10001','11111','10001','10001'),
    'B': ('11110','10001','11110','10001','11110'),
    'C': ('01111','10000','10000','10000','01111'),
    'D': ('11110','10001','10001','10001','11110'),
    'E': ('11111','10000','11110','10000','11111'),
    'F': ('11111','10000','11110','10000','10000'),
    'G': ('01111','10000','10111','10001','01111'),
    'H': ('10001','10001','11111','10001','10001'),
    'I': ('11111','00100','00100','00100','11111'),
    'J': ('00111','00010','00010','10010','01100'),
    'K': ('10001','10010','11100','10010','10001'),
    'L': ('10000','10000','10000','10000','11111'),
    'M': ('10001','11011','10101','10001','10001'),
    'N': ('10001','11001','10101','10011','10001'),
    'O': ('01110','10001','10001','10001','01110'),
    'P': ('11110','10001','11110','10000','10000'),
    'Q': ('01110','10001','10101','10010','01101'),
    'R': ('11110','10001','11110','10010','10001'),
    'S': ('01111','10000','01110','00001','11110'),
    'T': ('11111','00100','00100','00100','00100'),
    'U': ('10001','10001','10001','10001','01110'),
    'V': ('10001','10001','10001','01010','00100'),
    'W': ('10001','10001','10101','10101','01010'),
    'X': ('10001','01010','00100','01010','10001'),
    'Y': ('10001','01010','00100','00100','00100'),
    'Z': ('11111','00010','00100','01000','11111'),
    '0': ('01110','10011','10101','11001','01110'),
    '1': ('00100','01100','00100','00100','01110'),
    '2': ('01110','10001','00110','01000','11111'),
    '3': ('11110','00001','01110','00001','11110'),
    '4': ('10010','10010','11111','00010','00010'),
    '5': ('11111','10000','11110','00001','11110'),
    '6': ('01111','10000','11110','10001','01110'),
    '7': ('11111','00010','00100','01000','01000'),
    '8': ('01110','10001','01110','10001','01110'),
    '9': ('01110','10001','01111','00001','11110'),
    '+': ('00100','00100','11111','00100','00100'),
    '-': ('00000','00000','11111','00000','00000'),
}
LABELS = {
    'jump':'JMP', 'crouch':'CR', 'crouch_low':'LOW', 'inventory':'INV',
    'lean_l':'L', 'lean_r':'R', 'aim':'AIM', 'wheel':'WPN',
    'torch':'LGT', 'nightvision':'NV', 'launcher':'GL', 'drop':'DRP',
    'sprint':'RUN', 'knife':'KN', 'binoculars':'BIN', 'bolt':'BLT',
    'talk':'TLK', 'use':'USE', 'key':'KEY', 'gear_up':'G+', 'gear_down':'G-',
    'camera':'CAM', 'firemode':'FM', 'ammo_type':'AM', 'pda':'PDA',
    'quicksave':'SAV', 'chat':'CH', 'chat_team':'TCH', 'buy':'BUY',
    'scores':'SCR', 'skin':'SKN', 'team':'TM', 'vote':'VOT',
    'radio':'RAD', 'attack':'FIR', 'radio2':'R2', 'vote_yes':'YES',
    'vote_no':'NO', 'admin':'ADM', 'artefact':'ART', 'pause':'II',
    'exit':'EXT', 'console':'CON', 'load':'LOD', 'view1':'V1',
    'view2':'V2', 'view3':'V3', 'aim_throw':'THR', 'sleep':'ZZZ',
    'firemode_next':'F+', 'firemode_prev':'F-', 'medkit':'MED',
    'bandage':'BND', 'antirad':'RAD-', 'food':'EAT', 'reload':'RLD',
    'tasks':'TSK', 'screenshot':'PIC', 'zoom_in':'Z+', 'zoom_out':'Z-',
    'holster':'HID',
}
LEGACY = {
    'btn_normal': 'ui_touch_btn_normal',
    'btn_pressed': 'ui_touch_btn_pressed',
    'btn_active': 'ui_touch_btn_active',
    'stick_ring': 'ui_touch_joystick_ring',
    'wheel': 'ui_weapon_wheel',
}
GRAY = ('btn_normal', 'stick_ring', 'wheel')
SPECIAL = {'ui_touch_stick','ui_touch_joystick_ring','ui_touch_stick_zone',
           'ui_weapon_wheel','ui_wheel_bolt','ui_wheel_holster', *LEGACY.values()}


def label_for(name):
    for prefix in ('ui_touch_ic_', 'ui_touch_ammo_', 'ui_touch_gr_', 'ui_wheel_'):
        if name.startswith(prefix):
            key = name[len(prefix):]
            return LABELS.get(key, key.replace('x', 'X').replace('_', '').upper()[:5])
    raise ValueError(name)


def _pixel(pixels, side, x, y, rgba):
    x, y = int(x), int(y)
    if not (0 <= x < side and 0 <= y < side):
        return
    r, g, b, a = rgba
    offset = 4 * (y * side + x)
    pixels[offset:offset+4] = bytes((int(b), int(g), int(r), int(a)))


def _blend_pixel(pixels, side, x, y, rgba):
    x, y = int(x), int(y)
    if not (0 <= x < side and 0 <= y < side):
        return
    r, g, b, a = rgba
    if a <= 0:
        return
    offset = 4 * (y * side + x)
    old_b, old_g, old_r, old_a = pixels[offset:offset+4]
    inv = 255 - a

    # Keep the alpha denominator at full precision. Rounding it to an 8-bit
    # value before dividing the color channels can produce channel value 256
    # on partially transparent pixels (for example, amber pressed-state rims).
    out_a_num = 255 * a + old_a * inv
    if out_a_num <= 0:
        return
    out_r = (r * a * 255 + old_r * old_a * inv) // out_a_num
    out_g = (g * a * 255 + old_g * old_a * inv) // out_a_num
    out_b = (b * a * 255 + old_b * old_a * inv) // out_a_num
    out_a = (out_a_num + 127) // 255
    pixels[offset:offset+4] = bytes((out_b, out_g, out_r, out_a))


def _line(pixels, side, a, b, rgba, thickness=4.0):
    x1, y1 = a
    x2, y2 = b
    dx, dy = x2 - x1, y2 - y1
    length_sq = dx * dx + dy * dy
    radius = thickness * 0.5
    left = max(0, int(min(x1, x2) - radius - 1))
    right = min(side - 1, int(max(x1, x2) + radius + 1))
    top = max(0, int(min(y1, y2) - radius - 1))
    bottom = min(side - 1, int(max(y1, y2) + radius + 1))
    for y in range(top, bottom + 1):
        for x in range(left, right + 1):
            if length_sq:
                t = max(0.0, min(1.0, ((x + 0.5 - x1) * dx + (y + 0.5 - y1) * dy) / length_sq))
                px, py = x1 + t * dx, y1 + t * dy
            else:
                px, py = x1, y1
            distance = math.hypot(x + 0.5 - px, y + 0.5 - py)
            coverage = max(0.0, min(1.0, radius + 0.8 - distance))
            if coverage:
                rr, gg, bb, aa = rgba
                _blend_pixel(pixels, side, x, y, (rr, gg, bb, int(aa * coverage)))


def _path(pixels, side, points, rgba, thickness=4.0, closed=False):
    for a, b in zip(points, points[1:]):
        _line(pixels, side, a, b, rgba, thickness)
    if closed and len(points) > 2:
        _line(pixels, side, points[-1], points[0], rgba, thickness)


def _circle(pixels, side, cx, cy, radius, rgba, thickness=4.0, fill=False):
    outer = radius if fill else radius + thickness * 0.5
    inner = 0.0 if fill else max(0.0, radius - thickness * 0.5)
    left, right = max(0, int(cx - outer - 1)), min(side - 1, int(cx + outer + 1))
    top, bottom = max(0, int(cy - outer - 1)), min(side - 1, int(cy + outer + 1))
    for y in range(top, bottom + 1):
        for x in range(left, right + 1):
            d = math.hypot(x + 0.5 - cx, y + 0.5 - cy)
            if fill:
                coverage = max(0.0, min(1.0, outer + 0.8 - d))
            else:
                coverage = max(0.0, min(1.0, min(outer + 0.8 - d, d - inner + 0.8)))
            if coverage:
                rr, gg, bb, aa = rgba
                _blend_pixel(pixels, side, x, y, (rr, gg, bb, int(aa * coverage)))


def _rect(pixels, side, left, top, right, bottom, rgba, thickness=4.0, fill=False):
    if fill:
        for y in range(max(0, int(top)), min(side, int(bottom) + 1)):
            for x in range(max(0, int(left)), min(side, int(right) + 1)):
                _blend_pixel(pixels, side, x, y, rgba)
    else:
        _line(pixels, side, (left, top), (right, top), rgba, thickness)
        _line(pixels, side, (right, top), (right, bottom), rgba, thickness)
        _line(pixels, side, (right, bottom), (left, bottom), rgba, thickness)
        _line(pixels, side, (left, bottom), (left, top), rgba, thickness)


def _icon_stroke(pixels, side, points, thickness=5.0, closed=False):
    # A dark under-stroke keeps fine symbols readable over both bright scenes and glassy buttons.
    _path(pixels, side, points, (3, 9, 15, 185), thickness + 3.0, closed)
    _path(pixels, side, points, (239, 245, 248, 248), thickness, closed)


def _draw_icon(pixels, side, name):
    key = name
    for prefix in ("ui_touch_ic_", "ui_touch_ammo_", "ui_touch_gr_", "ui_wheel_"):
        if key.startswith(prefix):
            key = key[len(prefix):]
            break

    def stroke(points, thick=5.0, closed=False):
        _icon_stroke(pixels, side, points, thick, closed)

    def ring(cx, cy, radius, thick=4.5):
        _circle(pixels, side, cx, cy, radius, (3, 9, 15, 185), thick + 3)
        _circle(pixels, side, cx, cy, radius, (239, 245, 248, 248), thick)

    def dot(cx, cy, radius=4):
        _circle(pixels, side, cx, cy, radius, (239, 245, 248, 248), fill=True)

    # Every symbol is drawn on a 128x128 transparent canvas using clean,
    # high-contrast vector strokes rather than tiny bitmap abbreviations.
    if key in ("jump", "sprint"):
        ring(64, 25, 9, 5)
        stroke([(64, 37), (57, 60), (76, 68)], 5)
        stroke([(59, 48), (42, 58), (34, 49)], 5)
        stroke([(59, 49), (78, 48), (91, 38)], 5)
        if key == "sprint":
            stroke([(74, 68), (91, 85), (107, 82)], 5)
            stroke([(61, 60), (45, 84), (27, 90)], 5)
            stroke([(54, 74), (78, 91), (87, 106)], 5)
            stroke([(31, 35), (42, 35)], 3)
        else:
            stroke([(58, 60), (42, 87), (36, 105)], 5)
            stroke([(65, 63), (82, 85), (89, 105)], 5)
    elif key in ("crouch", "crouch_low"):
        ring(49, 41, 9, 5)
        stroke([(57, 48), (73, 62), (68, 76)], 5)
        stroke([(63, 56), (43, 62), (31, 75)], 5)
        stroke([(70, 67), (91, 75), (101, 91)], 5)
        stroke([(68, 76), (50, 94), (32, 99)], 5)
        stroke([(91, 91), (82, 104)], 5)
    elif key == "inventory":
        _rect(pixels, side, 31, 30, 97, 103, (3, 9, 15, 185), 8)
        _rect(pixels, side, 31, 30, 97, 103, (239, 245, 248, 248), 4)
        stroke([(46, 31), (46, 22), (82, 22), (82, 31)], 5)
        stroke([(31, 56), (97, 56)], 4)
        stroke([(52, 56), (52, 75), (76, 75), (76, 56)], 4)
    elif key in ("aim", "crosshair"):
        ring(64, 64, 22, 5)
        stroke([(64, 13), (64, 39)], 4)
        stroke([(64, 89), (64, 115)], 4)
        stroke([(13, 64), (39, 64)], 4)
        stroke([(89, 64), (115, 64)], 4)
        dot(64, 64, 3)
    elif key in ("lean_l", "lean_r", "zoom_in", "zoom_out"):
        if key.startswith("lean"):
            direction = -1 if key.endswith("l") else 1
            cx = 64 + direction * 8
            stroke([(cx - direction * 13, 34), (cx + direction * 19, 64), (cx - direction * 13, 94)], 7)
            stroke([(64 - direction * 28, 64), (64 + direction * 24, 64)], 5)
        else:
            ring(55, 54, 25, 6)
            stroke([(74, 74), (103, 103)], 7)
            stroke([(55, 40), (55, 68)] if key == "zoom_in" else [(42, 54), (68, 54)], 4)
            if key == "zoom_in":
                stroke([(41, 54), (69, 54)], 4)
    elif key in ("torch", "nightvision"):
        if key == "nightvision":
            stroke([(17, 64), (37, 45), (64, 38), (91, 45), (111, 64),
                    (91, 83), (64, 90), (37, 83)], 5, True)
            ring(64, 64, 14, 5)
            dot(64, 64, 4)
        else:
            stroke([(45, 90), (83, 52), (96, 65), (58, 103)], 8)
            stroke([(42, 84), (34, 76), (49, 61), (57, 69)], 5)
            stroke([(92, 40), (106, 26)], 4)
            stroke([(104, 48), (119, 48)], 4)
            stroke([(86, 24), (86, 10)], 4)
    elif key in ("launcher", "reload", "ammo_type", "ammo_545", "ammo_762x54",
                 "ammo_9x18", "ammo_9x19", "ammo_9x39", "ammo_12x70", "545", "762x54",
                 "9x18", "9x19", "9x39", "12x70"):
        stroke([(29, 47), (94, 47), (105, 61), (94, 75), (29, 75)], 6, True)
        stroke([(42, 48), (42, 74)], 4)
        stroke([(81, 47), (81, 75)], 4)
        if key == "launcher":
            stroke([(27, 39), (27, 83)], 5)
            stroke([(94, 42), (94, 80)], 5)
        else:
            stroke([(29, 91), (76, 91)], 4)
    elif key in ("drop", "holster"):
        if key == "holster":
            stroke([(37, 25), (89, 25), (81, 102), (46, 102)], 6, True)
            stroke([(46, 52), (80, 52)], 4)
            stroke([(56, 37), (72, 37)], 4)
        else:
            stroke([(64, 17), (64, 89)], 7)
            stroke([(35, 62), (64, 91), (93, 62)], 7)
            stroke([(30, 107), (98, 107)], 5)
    elif key in ("knife", "bolt"):
        if key == "bolt":
            stroke([(69, 12), (42, 67), (61, 67), (50, 116), (91, 53), (70, 53)], 6)
        else:
            stroke([(18, 84), (79, 23), (104, 19), (99, 45), (38, 106)], 6, True)
            stroke([(29, 94), (46, 111), (57, 100)], 5)
    elif key in ("binoculars",):
        ring(43, 70, 20, 6)
        ring(85, 70, 20, 6)
        stroke([(43, 49), (51, 29), (77, 29), (85, 49)], 5)
        stroke([(63, 31), (63, 47)], 5)
    elif key.startswith("gr_") or key in ("grenade", "artefact", "f1", "rgd5", "og7v", "vog25", "vog25r", "m203"):
        ring(64, 68, 23, 5)
        stroke([(51, 43), (53, 28), (75, 28), (78, 43)], 5)
        stroke([(54, 27), (45, 17), (38, 23)], 5)
        stroke([(78, 27), (91, 16)], 5)
        stroke([(91, 16), (101, 12)], 3)
    elif key in ("talk", "chat", "chat_team", "radio", "radio2"):
        stroke([(23, 29), (105, 29), (105, 82), (70, 82), (49, 101), (49, 82), (23, 82)], 5, True)
        for x in (43, 64, 85):
            dot(x, 56, 4)
    elif key in ("use", "key"):
        if key == "key":
            ring(42, 63, 17, 6)
            stroke([(59, 63), (109, 63), (109, 76), (95, 76), (95, 69), (83, 69)], 6)
        else:
            stroke([(25, 69), (45, 45), (65, 60), (84, 42), (104, 61)], 6)
            stroke([(44, 46), (58, 87), (76, 76), (84, 42)], 5)
            stroke([(58, 87), (42, 105)], 5)
    elif key in ("firemode", "firemode_next", "firemode_prev", "tasks", "scores"):
        for y in (36, 63, 90):
            stroke([(25, y), (42, y)], 5)
            stroke([(53, y), (103, y)], 5)
        for y in (36, 63, 90):
            dot(31, y, 2.5)
    elif key in ("pda", "screenshot", "camera", "view1", "view2", "view3"):
        _rect(pixels, side, 29, 23, 99, 105, (3, 9, 15, 185), 8)
        _rect(pixels, side, 29, 23, 99, 105, (239, 245, 248, 248), 4)
        stroke([(42, 39), (86, 39)], 4)
        if key in ("camera", "screenshot"):
            ring(64, 67, 17, 5)
            dot(64, 67, 5)
        else:
            stroke([(42, 55), (85, 55), (85, 86), (42, 86)], 4)
            stroke([(50, 96), (78, 96)], 3)
    elif key in ("quicksave", "save"):
        _rect(pixels, side, 27, 23, 101, 105, (3, 9, 15, 185), 8)
        _rect(pixels, side, 27, 23, 101, 105, (239, 245, 248, 248), 4)
        _rect(pixels, side, 42, 23, 84, 52, (239, 245, 248, 248), 4)
        _rect(pixels, side, 43, 69, 85, 92, (239, 245, 248, 248), 4)
    elif key in ("pause",):
        _rect(pixels, side, 38, 28, 54, 100, (239, 245, 248, 248), 1, True)
        _rect(pixels, side, 74, 28, 90, 100, (239, 245, 248, 248), 1, True)
    elif key in ("exit", "load"):
        if key == "exit":
            _rect(pixels, side, 28, 22, 76, 106, (239, 245, 248, 248), 5)
            stroke([(59, 65), (108, 65), (92, 49)], 6)
            stroke([(108, 65), (92, 81)], 6)
        else:
            stroke([(20, 47), (54, 47), (65, 60), (108, 60), (108, 105), (20, 105)], 6, True)
            stroke([(64, 88), (64, 17), (44, 37)], 6)
            stroke([(64, 17), (84, 37)], 6)
    elif key in ("console",):
        stroke([(30, 42), (49, 62), (30, 82)], 6)
        stroke([(58, 84), (100, 84)], 6)
    elif key in ("medkit", "bandage", "antirad", "food"):
        if key == "medkit":
            _rect(pixels, side, 25, 36, 103, 92, (239, 245, 248, 248), 5)
            stroke([(64, 46), (64, 82)], 7)
            stroke([(46, 64), (82, 64)], 7)
        elif key == "bandage":
            stroke([(27, 87), (87, 27), (102, 42), (42, 102)], 8)
            for x, y in ((49, 65), (64, 50), (77, 37)):
                dot(x, y, 3)
        elif key == "antirad":
            dot(64, 64, 6)
            for a in (0, 120, 240):
                theta = math.radians(a)
                pts = []
                for radius, angle in ((20, theta - .48), (52, theta - .48), (52, theta + .48), (20, theta + .48)):
                    pts.append((64 + radius * math.cos(angle), 64 + radius * math.sin(angle)))
                stroke(pts, 5, True)
        else:
            stroke([(26, 49), (94, 49), (89, 90), (37, 90), (26, 49)], 5)
            stroke([(36, 40), (51, 31), (72, 31), (88, 40)], 5)
            stroke([(44, 66), (84, 66)], 4)
    elif key in ("gear_up", "gear_down", "switch_weapon", "wheel"):
        stroke([(64, 19), (64, 109)], 5)
        stroke([(34, 48), (64, 19), (94, 48)], 7)
        stroke([(34, 80), (64, 109), (94, 80)], 7)
    elif key in ("buy", "team", "skin", "vote", "admin"):
        ring(64, 43, 13, 5)
        stroke([(34, 101), (42, 79), (64, 68), (86, 79), (94, 101)], 6)
    else:
        label = LABELS.get(key, key.replace("_", "").upper()[:5])
        scale = max(1, min(7, 54 // max(1, 6 * len(label) - 1)))
        width = (6 * len(label) - 1) * scale
        left, top = (side - width) // 2, (side - 5 * scale) // 2
        for i, char in enumerate(label):
            for row, bits in enumerate(FONT.get(char, FONT["?"] if "?" in FONT else FONT["X"])):
                for col, bit in enumerate(bits):
                    if bit == "1":
                        for dy in range(scale):
                            for dx in range(scale):
                                _pixel(pixels, side, left + (i * 6 + col) * scale + dx,
                                       top + row * scale + dy, (244, 248, 250, 255))


def _draw_button_texture(pixels, side, name, gray=False):
    cx = cy = (side - 1) * 0.5
    if name == "ui_weapon_wheel":
        colors = [(31, 42, 54), (166, 91, 37), (39, 100, 127), (145, 132, 75)]
        for y in range(side):
            for x in range(side):
                u, v = (x % 64 + .5) / 64, (y % 64 + .5) / 64
                radius = math.hypot(u - .5, 1.342 - v)
                angle = abs(math.atan2(u - .5, 1.342 - v))
                edge = min((radius - .59) * 64, (1.158 - radius) * 64,
                           (math.radians(25.4) - angle) * 48)
                alpha = int(max(0, min(1, edge)) * 225)
                rgb = colors[(x // 64) + 2 * (y // 64)]
                if gray:
                    avg = sum(rgb) // 3
                    rgb = (avg, avg, avg)
                _blend_pixel(pixels, side, x, y, (*rgb, alpha))
        # Fine metallic radial borders in all four atlas quadrants.
        for ox in (0, 64):
            for oy in (0, 64):
                _circle(pixels, side, ox + 31.5, oy + 31.5, 2, (220, 229, 235, 170), 1)
        return

    if name in ("ui_touch_btn_normal", "ui_touch_stick", "ui_touch_joystick_ring", "ui_touch_stick_zone"):
        for y in range(side):
            for x in range(side):
                d = math.hypot(x - cx, y - cy)
                if d > 61:
                    continue
                fade = max(0.0, min(1.0, (61 - d) / 10.0))
                if name == "ui_touch_btn_normal":
                    rgb = (23 + int(19 * fade), 33 + int(21 * fade), 43 + int(24 * fade))
                    if gray:
                        average = sum(rgb) // 3
                        rgb = (average, average, average)
                    alpha = int((132 + 24 * fade) * max(0.0, min(1.0, (62 - d) / 3.0)))
                elif name == "ui_touch_stick":
                    rgb, alpha = (25, 39, 52), 210
                else:
                    if d < 49:
                        continue
                    rgb, alpha = (185, 198, 208), (75 if name == "ui_touch_stick_zone" else 210)
                    if gray:
                        rgb = (195, 195, 195)
                _blend_pixel(pixels, side, x, y, (*rgb, alpha))
        if name == "ui_touch_btn_normal":
            _circle(pixels, side, cx, cy, 57, (186, 202, 214, 160), 2.2)
            _circle(pixels, side, cx, cy, 51, (5, 12, 20, 170), 1.1)
            _circle(pixels, side, cx, cy, 44, (150, 170, 184, 60), 1)
            _circle(pixels, side, cx - 32, cy - 33, 2.1, (230, 238, 244, 150), fill=True)
            _circle(pixels, side, cx + 32, cy - 33, 2.1, (230, 238, 244, 150), fill=True)
        elif name == "ui_touch_stick":
            _circle(pixels, side, cx, cy, 57, (207, 218, 226, 180), 3)
            _circle(pixels, side, cx, cy, 47, (6, 14, 22, 170), 2)
            _circle(pixels, side, cx - 6, cy - 8, 31, (122, 143, 159, 60), 2)
        else:
            ring_alpha = 105 if name == "ui_touch_stick_zone" else 215
            inner_alpha = 75 if name == "ui_touch_stick_zone" else 150
            _circle(pixels, side, cx, cy, 57, (214, 224, 231, ring_alpha), 3)
            _circle(pixels, side, cx, cy, 48, (5, 12, 20, inner_alpha), 1.5)
        return

    if name in ("ui_touch_btn_pressed", "ui_touch_btn_active"):
        color = (255, 173, 60) if name == "ui_touch_btn_pressed" else (106, 229, 150)
        for y in range(side):
            for x in range(side):
                d = math.hypot(x - cx, y - cy)
                if d <= 58:
                    fade = max(0, min(1, (58 - d) / 18))
                    if fade > 0:
                        _blend_pixel(pixels, side, x, y, (*color, int(22 * fade)))
        _circle(pixels, side, cx, cy, 57, (*color, 245), 4.4)
        _circle(pixels, side, cx, cy, 49, (*color, 120), 1.5)
        _circle(pixels, side, cx - 36, cy - 35, 2.2, (*color, 220), fill=True)
        return


def make_texture(name, gray=False):
    side = 128
    pixels = bytearray(side * side * 4)
    if name in SPECIAL and not name.startswith('ui_wheel_'):
        _draw_button_texture(pixels, side, name, gray)
    else:
        _draw_icon(pixels, side, name)
    # Match the BGRA8 DDS layout used by the mobile texture loader.
    header = struct.pack('<31I', 124, 0x100f, side, side, side*4, 0, 1, *([0]*11),
                         32, 0x41, 0, 32, 0xff0000, 0xff00, 0xff, 0xff000000, 0x1000, 0, 0, 0, 0)
    return b'DDS ' + header + pixels


def validate_generated(raw):
    fields = struct.unpack_from('<31I', raw, 4)
    height, width = fields[2:4]
    if (raw[:4] != b'DDS ' or fields[0] != 124 or fields[18] != 32 or
            fields[19:26] != (0x41,0,32,0xff0000,0xff00,0xff,0xff000000) or
            width != 128 or height != width or fields[4] != width*4 or
            len(raw) != 128 + width*height*4):
        raise ValueError('invalid fallback BGRA8 DDS')
    alpha = raw[131::4]
    if min(alpha) != 0 or max(alpha) == 0:
        raise ValueError('invalid fallback alpha')


def usable_touch_texture(path):
    # Do not reinterpret compressed or KTX texture payloads. Validate the
    # uncompressed mobile icon variant that we can inspect without codecs.
    with open(path, 'rb') as f:
        header = f.read(128)
        if header.startswith(b'\xabKTX 11\xbb\r\n\x1a\n') or header.startswith(b'\xabKTX 20\xbb\r\n\x1a\n'):
            return os.path.getsize(path) > 128
        if len(header) != 128 or header[:4] != b'DDS ':
            return False
        fields = struct.unpack_from('<31I', header, 4)
        height, width = fields[2:4]
        if fields[0] != 124 or fields[18] != 32 or not (width and height):
            return False
        if fields[19] & 4:  # compressed DDS: keep the original
            return os.path.getsize(path) > 128
        if fields[21] != 32 or fields[25] != 0xff000000 or fields[4] != 4*width:
            return False
        if os.path.getsize(path) < 128 + 4*width*height:
            return False
        alpha = f.read(4*width*height)[3::4]
        return bool(alpha) and max(alpha) > 0 and min(alpha) < 255


def complete_touch_assets(overlay, hud_path, temp_dir):
    source = Path(hud_path).read_text(encoding='utf-8')
    names = set(re.findall(r'"(ui_touch_(?:ic_|ammo_|gr_)[a-z0-9_]+)"', source)) | SPECIAL
    root = 'textures/ui/'
    count = 0

    def ensure(rel, name, gray=False, alias=None):
        nonlocal count
        if rel in overlay and usable_touch_texture(overlay[rel]):
            return
        if rel in overlay:
            print('Invalid bundled touch texture, using fallback:', rel)
        if alias is not None:
            overlay[rel] = overlay[alias]
            return
        raw = make_texture(name,gray)
        validate_generated(raw)
        destination = Path(temp_dir) / ('touch_' + rel.replace('/','_'))
        destination.write_bytes(raw)
        overlay[rel] = str(destination)
        count += 1

    for name in sorted(names):
        ensure(root + name + '.dds', name)
    for part, legacy in LEGACY.items():
        ensure(root + 'touch_styles/standard/' + part + '.dds', legacy,
               alias=root + legacy + '.dds')
        if part in GRAY:
            ensure(root + 'touch_styles/standard/' + part + '_gray.dds', legacy, gray=True)
    print(f'Touch assets: {len(names)} legacy names, 8 standard style entries, {count} original fallbacks')
