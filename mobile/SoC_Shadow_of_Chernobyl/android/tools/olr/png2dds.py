"""png2dds: OLR ships textures/ui/ui_iconstotal.dds as a PNG (D3DX loads it by content, our loader needs a real DDS).
Writes an uncompressed A8R8G8B8 DDS with the same pixels (lossless).  usage: png2dds.py in out"""
import struct
import sys
import zlib

src, dst = sys.argv[1], sys.argv[2]
data = open(src, 'rb').read()
assert data[:8] == b'\x89PNG\r\n\x1a\n'
pos = 8
idat = b''
w = h = ct = bd = il = 0
while pos < len(data):
    n, typ = struct.unpack('>I4s', data[pos:pos + 8])
    body = data[pos + 8:pos + 8 + n]
    pos += 12 + n
    if typ == b'IHDR':
        w, h, bd, ct, _, _, il = struct.unpack('>IIBBBBB', body)
    elif typ == b'IDAT':
        idat += body
assert bd == 8 and il == 0 and ct in (2, 6), (bd, ct, il)
bpp = 4 if ct == 6 else 3
raw = zlib.decompress(idat)
stride = w * bpp
out = bytearray(h * stride)
prev = bytearray(stride)
p = 0
for y in range(h):
    f = raw[p]
    p += 1
    line = bytearray(raw[p:p + stride])
    p += stride
    if f == 1:
        for i in range(bpp, stride):
            line[i] = (line[i] + line[i - bpp]) & 255
    elif f == 2:
        for i in range(stride):
            line[i] = (line[i] + prev[i]) & 255
    elif f == 3:
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            line[i] = (line[i] + ((a + prev[i]) >> 1)) & 255
    elif f == 4:
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
            pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
            line[i] = (line[i] + pr) & 255
    out[y * stride:(y + 1) * stride] = line
    prev = line

# RGBA -> BGRA bytes (A8R8G8B8 little endian)
px = bytearray(w * h * 4)
for i in range(w * h):
    r, g, b = out[i * bpp], out[i * bpp + 1], out[i * bpp + 2]
    a = out[i * bpp + 3] if bpp == 4 else 255
    px[i * 4:i * 4 + 4] = bytes((b, g, r, a))

hdr = bytearray(128)
hdr[0:4] = b'DDS '
struct.pack_into('<I', hdr, 4, 124)
struct.pack_into('<I', hdr, 8, 0x1 | 0x2 | 0x4 | 0x8 | 0x1000)  # caps height width pitch pixelformat
struct.pack_into('<I', hdr, 12, h)
struct.pack_into('<I', hdr, 16, w)
struct.pack_into('<I', hdr, 20, w * 4)
struct.pack_into('<I', hdr, 28, 1)
struct.pack_into('<I', hdr, 76, 32)
struct.pack_into('<I', hdr, 80, 0x41)  # RGB | ALPHAPIXELS
struct.pack_into('<I', hdr, 88, 32)
struct.pack_into('<IIII', hdr, 92, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000)
struct.pack_into('<I', hdr, 108, 0x1000)
open(dst, 'wb').write(bytes(hdr) + bytes(px))
print('ok', w, h)
