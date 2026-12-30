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
    r, g, b, a = rgba
    offset = 4 * (y * side + x)
    pixels[offset:offset+4] = bytes((b,g,r,a))


def make_texture(name, gray=False):
    # Wheel is a 2x2 state atlas; the HUD meshes already supply sector geometry.
    # A softly edged flat color per quadrant is enough, independent of game art.
    wheel = name == 'ui_weapon_wheel'
    side = 128 if wheel else 64
    pixels = bytearray(side * side * 4)
    if wheel:
        colors = [(36,44,55), (193,119,42), (45,119,149), (190,159,74)]
        for y in range(side):
            for x in range(side):
                u, v = (x % 64 + .5)/64, (y % 64 + .5)/64
                r = math.hypot(u - .5, 1.342 - v)
                a = abs(math.atan2(u - .5, 1.342 - v))
                edge = min((r-.59)*64, (1.158-r)*64, (math.radians(25.4)-a)*48)
                alpha = int(max(0,min(1,edge))*208)
                rgb = colors[(x//64) + 2*(y//64)]
                if gray:
                    rgb = (sum(rgb)//3,)*3
                _pixel(pixels,side,x,y,(*rgb,alpha))
    elif name in SPECIAL and not name.startswith('ui_wheel_'):
        ring_only = name in ('ui_touch_joystick_ring','ui_touch_stick_zone','ui_touch_btn_pressed','ui_touch_btn_active')
        rim = {'ui_touch_btn_pressed': (255,195,70), 'ui_touch_btn_active': (105,235,140)}.get(name,(200,210,220))
        if gray:
            rim = (210,)*3
        for y in range(side):
            for x in range(side):
                d = math.hypot(x-31.5,y-31.5)
                rim_alpha = int(max(0,min(1,31-d,d-25))*220)
                if rim_alpha:
                    _pixel(pixels,side,x,y,(*rim,rim_alpha))
                elif not ring_only and d <= 26:
                    _pixel(pixels,side,x,y,(48,48,48,120) if gray else (36,43,51,120))
    else:
        label = label_for(name)
        scale = max(1,min(7, 54 // (6*len(label)-1)))
        width = (6*len(label)-1)*scale
        left, top = (side-width)//2, (side-5*scale)//2
        for i, char in enumerate(label):
            for row, bits in enumerate(FONT[char]):
                for col, bit in enumerate(bits):
                    if bit == '1':
                        for dy in range(scale):
                            for dx in range(scale):
                                _pixel(pixels,side,left+(i*6+col)*scale+dx,
                                       top+row*scale+dy,(244,248,250,255))
    # Match the BGRA8 DDS layout already used by bundled mobile icons.
    header = struct.pack('<31I',124,0x100f,side,side,side*4,0,1,*([0]*11),
                         32,0x41,0,32,0xff0000,0xff00,0xff,0xff000000,0x1000,0,0,0,0)
    return b'DDS ' + header + pixels


def validate_generated(raw):
    fields = struct.unpack_from('<31I', raw, 4)
    height, width = fields[2:4]
    if (raw[:4] != b'DDS ' or fields[0] != 124 or fields[18] != 32 or
            fields[19:26] != (0x41,0,32,0xff0000,0xff00,0xff,0xff000000) or
            width not in (64,128) or height != width or fields[4] != width*4 or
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
