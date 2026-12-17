#!/usr/bin/env python3
"""Полный APK (Тень Чернобыля, Чистое небо, Зов Припяти): данные игры вшиты в assets/pack (см. PackInstaller.kt).

    python3 android/tools/pack_full_apk.py <base.apk> <каталог-данных> <выход.apk> [id]
    apksigner sign --ks ~/.android/debug.keystore --ks-pass pass:android --v1-signing-enabled false \
        --alignment-preserved true --out full.apk <выход.apk>
    zipalign -c -P 16 4 full.apk

Без --alignment-preserved true apksigner переставляет записи и сбивает выравнивание библиотек: APK не ставится
(INSTALL_FAILED_INVALID_APK, «library ... is not PAGE(4096)-aligned»).

<каталог-данных> -- то, что обычно лежит в /sdcard/Android/data/<пакет>/files:
fsgame.ltx, gamedata/ (правки порта поверх архивов) и архивы игры: gamedata.db0 ... у Тени Чернобыля,
levels/, resources/, localization/<язык>/, mp/, patches/ у Чистого неба и Зова Припяти.
Файлы кладутся в APK со сжатием deflate 9 (без потерь, архивы игры уже сжаты внутри, поэтому выигрыш
умеренный); при первом запуске приложение распаковывает их в папку ресурсов. Подпись базового APK
снимается и ставится заново ключом отладки (тем же, что у gradle assembleDebug), поэтому установка
поверх прежней сборки сохраняет данные.

Архив пишется вручную, без ZIP64: zipfile из Python за порогом 2 ГБ пишет ZIP64, а apksigner и установщик
Android ждут обычный формат (смещения до 4 ГБ). zipalign архивы больше 2 ГБ не открывает, поэтому
несжатые записи (библиотеки -- по 16 КБ, остальное -- по 4 байта) выравниваются здесь же.
"""
import os
import struct
import sys
import time
import zipfile
import zlib

LEVEL = 9
CHUNK = 1 << 20
LIMIT = 0xFFFFFFFF


def dos_time(ts):
    t = time.localtime(ts)
    year = max(t.tm_year, 1980)
    return (t.tm_hour << 11 | t.tm_min << 5 | t.tm_sec // 2), ((year - 1980) << 9 | t.tm_mon << 5 | t.tm_mday)


class Zip:
    def __init__(self, path):
        self.f = open(path, "w+b")
        self.entries = []

    def add(self, name, chunks, deflate, mtime, align=0):
        """chunks -- итератор кусков данных. Заголовок пишется с нулями и дописывается после данных."""
        raw = name.encode("utf-8")
        pos = self.f.tell()
        extra = b""
        if align:
            base = pos + 30 + len(raw)
            pad = (-base) % align
            if 0 < pad < 4:
                pad += align
            if pad:
                extra = struct.pack("<HH", 0xD935, pad - 4) + bytes(pad - 4)
        dtime, ddate = dos_time(mtime)
        method = 8 if deflate else 0
        self.f.write(struct.pack("<IHHHHHIIIHH", 0x04034B50, 20, 0x0800, method, dtime, ddate, 0, 0, 0,
                                 len(raw), len(extra)) + raw + extra)
        comp = zlib.compressobj(LEVEL, zlib.DEFLATED, -15) if deflate else None
        crc = 0
        usize = 0
        csize = 0
        for chunk in chunks:
            crc = zlib.crc32(chunk, crc)
            usize += len(chunk)
            out = comp.compress(chunk) if comp else chunk
            csize += len(out)
            self.f.write(out)
        if comp:
            tail = comp.flush()
            csize += len(tail)
            self.f.write(tail)
        end = self.f.tell()
        self.f.seek(pos + 14)
        self.f.write(struct.pack("<III", crc & LIMIT, csize, usize))
        self.f.seek(end)
        if end > LIMIT or csize > LIMIT or usize > LIMIT:
            raise SystemExit(f"{name}: больше 4 ГБ -- обычный (не ZIP64) формат не подходит")
        self.entries.append((raw, method, dtime, ddate, crc & LIMIT, csize, usize, pos))

    def close(self):
        cd_start = self.f.tell()
        for raw, method, dtime, ddate, crc, csize, usize, pos in self.entries:
            self.f.write(struct.pack("<IHHHHHHIIIHHHHHII", 0x02014B50, (3 << 8) | 20, 20, 0x0800, method, dtime,
                                     ddate, crc, csize, usize, len(raw), 0, 0, 0, 0, 0o100644 << 16, pos) + raw)
        cd_size = self.f.tell() - cd_start
        if cd_start > LIMIT or len(self.entries) > 0xFFFF:
            raise SystemExit("архив не вмещается в обычный формат ZIP")
        self.f.write(struct.pack("<IHHHHIIH", 0x06054B50, 0, 0, len(self.entries), len(self.entries), cd_size,
                                 cd_start, 0))
        self.f.close()


def file_chunks(path):
    with open(path, "rb") as f:
        while True:
            chunk = f.read(CHUNK)
            if not chunk:
                break
            yield chunk


def main():
    base, src, out = sys.argv[1:4]
    pack_id = sys.argv[4] if len(sys.argv) > 4 else time.strftime("%Y%m%d-%H%M%S")

    files = []  # (путь в папке ресурсов, путь на диске, режим)
    # Все файлы, со вложенными папками: у Чистого неба и Зова Припяти архивы лежат в levels/, resources/,
    # localization/<язык>/... Ссылки на архивы в другом месте разворачиваются.
    for dirpath, dirs, names in os.walk(src, followlinks=True):
        dirs[:] = sorted(d for d in dirs if not d.startswith("."))
        for name in sorted(names):
            if name.endswith(".part") or name.startswith("."):
                continue
            full = os.path.join(dirpath, name)
            rel = os.path.relpath(full, src).replace(os.sep, "/")
            files.append((rel, full, "k" if ".db" in name and not rel.startswith("gamedata/") else "o"))
    total = sum(os.path.getsize(f[1]) for f in files)
    print(f"{len(files)} files, {total / 2**30:.2f} GiB", flush=True)

    started = time.time()
    zout = Zip(out)
    with zipfile.ZipFile(base) as zin:
        for info in zin.infolist():
            if info.is_dir():
                continue
            if info.filename.startswith("META-INF/") and info.filename.upper().endswith(
                    (".SF", ".RSA", ".DSA", ".EC", ".MF")):
                continue  # подпись поставит apksigner
            stored = info.compress_type == zipfile.ZIP_STORED
            align = (16384 if info.filename.endswith(".so") else 4) if stored else 0
            mtime = time.mktime(info.date_time + (0, 0, -1))
            zout.add(info.filename, [zin.read(info)], not stored, mtime, align)

    manifest = [f"id\t{pack_id}"]
    for rel, full, mode in files:
        manifest.append(f"{rel}\t{os.path.getsize(full)}\t{mode}")
    zout.add("assets/pack/manifest.txt", ["\n".join(manifest).encode("utf-8") + b"\n"], True, time.time())

    done = 0
    for rel, full, _mode in files:
        size = os.path.getsize(full)
        zout.add("assets/pack/" + rel, file_chunks(full), True, os.path.getmtime(full))
        done += size
        if size > (50 << 20) or done == total:
            print(f"{done / 2**30:6.2f}/{total / 2**30:.2f} GiB  {rel}  {time.time() - started:.0f} s", flush=True)
    zout.close()
    print(f"{os.path.getsize(out) / 2**30:.3f} GiB written", flush=True)


if __name__ == "__main__":
    main()
