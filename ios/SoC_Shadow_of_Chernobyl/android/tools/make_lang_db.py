#!/usr/bin/env python3
"""Языковой архив для движка (localization/<код>/*.db): файлы кладутся без сжатия.

Формат -- как у архивов игры (CLocatorAPI::LoadArchive): чанк 666 -- ini-заголовок, чанк 0 -- данные файлов подряд,
чанк 1 -- оглавление: u16 длина имени + 16, u32 размер, u32 размер в архиве (тот же -- без сжатия), u32 crc, имя, u32 смещение.

  make_lang_db.py <выход.db> <каталог>=<префикс в архиве> [...]
Например: make_lang_db.py xeng.db EE/config/text/eng=config\\text\\eng EE/sounds/localization/eng=sounds
"""
import os
import struct
import sys
import zlib


def collect(src, prefix):
    out = []
    for root, _, names in os.walk(src):
        for n in sorted(names):
            if n.endswith(('~', '.tmp')):
                continue
            full = os.path.join(root, n)
            rel = os.path.relpath(full, src).replace('/', '\\')
            name = (prefix.rstrip('\\') + '\\' + rel) if prefix else rel
            out.append((name, full))
    return out


def main():
    out_path = sys.argv[1]
    files = []
    for arg in sys.argv[2:]:
        src, _, prefix = arg.partition('=')
        files += collect(src, prefix)
    header = b'[header]\r\nauto_load = true\r\nentry_point = gamedata\r\n'
    with open(out_path, 'wb') as f:
        f.write(struct.pack('<II', 666, len(header)))
        f.write(header)
        data_start = f.tell() + 8
        total = 0
        entries = []
        f.write(struct.pack('<II', 0, 0))  # размер чанка данных допишем в конце
        for name, full in files:
            with open(full, 'rb') as g:
                blob = g.read()
            entries.append((name, len(blob), zlib.crc32(blob) & 0xFFFFFFFF, f.tell()))
            f.write(blob)
            total += len(blob)
        dir_blob = b''
        for name, size, crc, ptr in entries:
            nb = name.encode('cp1251')
            dir_blob += struct.pack('<HIII', len(nb) + 16, size, size, crc) + nb + struct.pack('<I', ptr)
        f.write(struct.pack('<II', 1, len(dir_blob)))
        f.write(dir_blob)
        f.seek(data_start - 8)
        f.write(struct.pack('<II', 0, total))
    print(out_path, len(files), 'files', total, 'bytes')


if __name__ == '__main__':
    main()
