#!/usr/bin/env python3
"""Unsigned .ipa with the game data inside (Shadow of Chernobyl, Clear Sky, Call of Pripyat).

    python3 ios/package_ipa.py <cs|soc|cop> <engine> <data-dir> <out.ipa> [--version 2026.10.23]

<engine>    the iOS executable (build-ios: bin/arm64/Release/StalkerMobile), stripped here;
<data-dir>  what the Android build keeps in the app's resource folder: fsgame.ltx, gamedata/
            and the game's archives (levels/, resources/, localization/, mp/, patches/ for CS
            and CoP, gamedata.db* for SoC) -- e.g. ~/pack_full_cs. Symbolic links are followed.

Layout of the bundle (see src/xrEngine/ios_platform.mm for how it is used at run time):

    Payload/StalkerMobile.app/StalkerMobile      engine
    Payload/StalkerMobile.app/Info.plist
    Payload/StalkerMobile.app/Icon-*.png
    Payload/StalkerMobile.app/Data/...           game data, read-only
    Payload/StalkerMobile.app/Data/ios_args.txt  launch arguments (-cs/-soc/-cop ...)

The .ipa is not signed: installing signs it with the player's Apple ID (xtool install,
Sideloadly, AltStore). No Xcode involved anywhere.

Files go into the zip straight from <data-dir>, no staging copy. Above 4 GB the archive
becomes ZIP64, which installd and the sideloading tools read.
"""
import argparse
import os
import plistlib
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))

# SDK, под которым исполняемый файл «собран» по заголовку Mach-O. iOS 27 не запускает приложения, собранные SDK 27
# без UIScene (SDL2 сцен не знает): «UIScene life cycle is required for apps built with this SDK». Поведение системы
# решает версия SDK из LC_BUILD_VERSION, поэтому пишем 26.0.
STAMP_SDK = os.environ.get("IOS_STAMP_SDK", "26.0")


def stamp_sdk(path, version):
    import struct
    major, minor = (int(x) for x in version.split("."))
    packed = (major << 16) | (minor << 8)
    with open(path, "r+b") as f:
        magic, _cpu, _sub, _ft, ncmds, _size, _flags, _res = struct.unpack("<IiiIIIII", f.read(32))
        if magic != 0xFEEDFACF:
            raise SystemExit("не 64-битный Mach-O: " + path)
        off = 32
        for _ in range(ncmds):
            f.seek(off)
            cmd, size = struct.unpack("<II", f.read(8))
            if cmd == 0x32:  # LC_BUILD_VERSION: platform, minos, sdk
                f.seek(off + 8)
                platform, minos, sdk = struct.unpack("<III", f.read(12))
                f.seek(off + 16)
                f.write(struct.pack("<I", packed))
                print(f"LC_BUILD_VERSION: sdk {sdk >> 16}.{(sdk >> 8) & 255} -> {version}")
                return
            off += size
    raise SystemExit("нет LC_BUILD_VERSION")


GAMES = {
    'cs': dict(bundle_id='app.stalker.clearsky', name='S.T.A.L.K.E.R. Clear Sky',
               args='-cs -nointro -nosplash'),
    'soc': dict(bundle_id='app.stalker.shadowofchernobyl', name='S.T.A.L.K.E.R. Shadow of Chernobyl',
                args='-soc -nointro -nosplash'),
    'cop': dict(bundle_id='app.stalker.callofpripyat', name='S.T.A.L.K.E.R. Call of Pripyat',
                args='-cop -nointro -nosplash'),
}

EXECUTABLE = 'StalkerMobile'
MIN_IOS = os.environ.get("IOS_MIN_VERSION", "15.0")
SDK_VERSION = os.environ.get('IOS_SDK_VERSION', '27.1')


def info_plist(game, version, build, name=None, code=0):
    g = GAMES[game]
    icons = {'CFBundlePrimaryIcon': {'CFBundleIconFiles': ['Icon-60'], 'CFBundleIconName': 'AppIcon'}}
    icons_ipad = {'CFBundlePrimaryIcon': {'CFBundleIconFiles': ['Icon-60', 'Icon-76', 'Icon-83.5'],
                                          'CFBundleIconName': 'AppIcon'}}
    landscape = ['UIInterfaceOrientationLandscapeLeft', 'UIInterfaceOrientationLandscapeRight']
    return {
        'CFBundleDevelopmentRegion': 'ru',
        'CFBundleExecutable': EXECUTABLE,
        'CFBundleIdentifier': g['bundle_id'],
        'CFBundleInfoDictionaryVersion': '6.0',
        'CFBundleName': g['name'][:15],
        'CFBundleDisplayName': g['name'],
        'CFBundlePackageType': 'APPL',
        'CFBundleShortVersionString': version,
        # Полная версия для сайта и отчётов (как versionName/versionCode на Android).
        'XRVersionName': name or version,
        'XRVersionCode': code,
        'CFBundleVersion': build,
        'CFBundleSupportedPlatforms': ['iPhoneOS'],
        'CFBundleIcons': icons,
        'CFBundleIcons~ipad': icons_ipad,
        'DTPlatformName': 'iphoneos',
        'DTPlatformVersion': SDK_VERSION,
        'DTSDKName': 'iphoneos' + SDK_VERSION,
        'MinimumOSVersion': MIN_IOS,
        'LSRequiresIPhoneOS': True,
        'UIDeviceFamily': [1, 2],
        'UIRequiredDeviceCapabilities': ['arm64', 'metal'],
        # Без экрана запуска iOS считает приложение старым и показывает его не на весь экран.
        'UILaunchScreen': {'UIColorName': '', 'UIImageRespectsSafeAreaInsets': False},
        'UISupportedInterfaceOrientations': landscape,
        'UISupportedInterfaceOrientations~ipad': landscape,
        'UIRequiresFullScreen': True,
        'UIStatusBarHidden': True,
        'UIViewControllerBasedStatusBarAppearance': False,
        # «Документы» приложения (сохранения, user.ltx, раскладка, моды в gamedata) -- в «Файлах» и в Finder.
        'UIFileSharingEnabled': True,
        'LSSupportsOpeningDocumentsInPlace': True,
        # 120 Гц на iPhone с ProMotion: без этого ключа CAMetalLayer ограничен 60 кадрами.
        'CADisableMinimumFrameDurationOnPhone': True,
        # Курсор мыши/трекпада как события указателя (мышь как «палец», как на Android).
        'UIApplicationSupportsIndirectInputEvents': True,
        # Геймпады и игровой режим iOS.
        'GCSupportsControllerUserInteraction': True,
        'GCSupportedGameControllers': [{'ProfileName': 'ExtendedGamepad'}],
        'GCSupportsGameMode': True,
        'LSApplicationCategoryType': 'public.app-category.action-games',
        # Сетевая игра: локальная сеть спрашивает разрешение с этим текстом; Wi-Fi не засыпает во время игры.
        'NSLocalNetworkUsageDescription':
            'Сетевая игра: поиск серверов и подключение к игрокам в локальной сети.',
        'UIRequiresPersistentWiFi': True,
        'ITSAppUsesNonExemptEncryption': False,
        # Сигнал «играет сейчас»: запасной http к сайту, если https не открывается (как у Android).
        'NSAppTransportSecurity': {'NSExceptionDomains': {'mobilestalker.ru': {
            'NSExceptionAllowsInsecureHTTPLoads': True, 'NSIncludesSubdomains': True}}},
    }


def walk_data(root):
    """(путь в архиве относительно Data/, путь на диске), ссылки раскрываются."""
    out = []
    for d, dirs, files in os.walk(root, followlinks=True):
        dirs.sort()
        for f in sorted(files):
            if f.endswith('.part') or f == '.pack_id':
                continue
            full = os.path.join(d, f)
            rel = os.path.relpath(full, root).replace(os.sep, '/')
            out.append((rel, full))
    return out


def add_file(z, arc, src, mode=0o644, compress=True):
    info = zipfile.ZipInfo.from_file(src, arc)
    info.external_attr = (0o100000 | mode) << 16
    info.compress_type = zipfile.ZIP_DEFLATED if compress else zipfile.ZIP_STORED
    with open(src, 'rb') as f, z.open(info, 'w', force_zip64=os.path.getsize(src) > 0x7FFFFFFF) as w:
        shutil.copyfileobj(f, w, 1 << 20)


def add_bytes(z, arc, data, mode=0o644):
    info = zipfile.ZipInfo(arc, time.localtime()[:6])
    info.external_attr = (0o100000 | mode) << 16
    info.compress_type = zipfile.ZIP_DEFLATED
    z.writestr(info, data)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('game', choices=sorted(GAMES))
    ap.add_argument('engine')
    ap.add_argument('data')
    ap.add_argument('out')
    ap.add_argument('--version', default=time.strftime('%Y.%m.%d'))
    ap.add_argument('--name', default=None, help='полная версия для сайта, например "1.0006.002.24 OBT"')
    ap.add_argument('--code', type=int, default=0, help='номер сборки, как versionCode на Android')
    ap.add_argument('--build', default=time.strftime('%Y%m%d%H%M'))
    ap.add_argument('--icons', default=None)
    ap.add_argument('--no-data', action='store_true',
                    help='только движок: данные уже лежат в контейнере (Library/GameData)')
    ap.add_argument('--strip', default=os.path.expanduser('~/ios/llvm/bin/llvm-strip'))
    a = ap.parse_args()

    if not a.no_data and not os.path.isfile(os.path.join(a.data, 'fsgame.ltx')):
        sys.exit(f'нет {a.data}/fsgame.ltx -- это не папка данных игры')
    icons = a.icons or os.path.join(HERE, 'res', a.game)
    app = f'Payload/{EXECUTABLE}.app/'

    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, EXECUTABLE)
        shutil.copyfile(a.engine, exe)
        # Только локальные символы: глобальные остаются для dladdr() в журнале вылетов.
        subprocess.run([a.strip, '-x', exe], check=True)
        if STAMP_SDK != "preserve":
            stamp_sdk(exe, STAMP_SDK)

        files = [] if a.no_data else walk_data(a.data)
        port_files = walk_data(os.path.join(HERE, '..', 'res', 'gamedata')) if a.no_data and a.game == 'cop' else []
        if a.no_data and a.game == 'cop':
            overlay = dict(port_files)
            overlay.update(walk_data(os.path.join(HERE, '..', 'android', 'gamedata')))
            # The public tree lacks part of the original mobile icon pack.
            # Generate original, uncompressed RGBA DDS fallback assets only for missing files.
            import re
            hud = os.path.join(HERE, '..', 'src', 'xrGame', 'HUDManager.cpp')
            with open(hud, encoding='utf-8') as f:
                names = set(re.findall(r'"(ui_touch_(?:ic_|ammo_|gr_|btn_)[a-z0-9_]+)"', f.read()))
            names.update(('ui_touch_stick', 'ui_touch_joystick_ring', 'ui_touch_stick_zone'))
            import struct
            glyphs = {'jump':'J','crouch':'C','inventory':'I','aim':'A','wheel':'W','sprint':'S','reload':'R','use':'E','attack':'F','pda':'P','torch':'L','quicksave':'Q','pause':'II'}
            patterns = {'A':['01110','10001','11111','10001','10001'],'C':['01111','10000','10000','10000','01111'],'E':['11111','10000','11110','10000','11111'],'F':['11111','10000','11110','10000','10000'],'I':['111','010','010','010','111'],'J':['00111','00010','00010','10010','01100'],'L':['10000','10000','10000','10000','11111'],'P':['11110','10001','11110','10000','10000'],'Q':['01110','10001','10101','10010','01101'],'R':['11110','10001','11110','10010','10001'],'S':['01111','10000','01110','00001','11110'],'W':['10001','10001','10101','10101','01010']}
            for name in sorted(names):
                rel = 'textures/ui/' + name + '.dds'
                if rel in overlay:
                    continue
                side = 64
                pixels = bytearray(side * side * 4)
                base = 'btn_' in name or 'stick' in name or 'ring' in name
                glyph = glyphs.get(name.removeprefix('ui_touch_ic_'), name.split('_')[-1][:1].upper())
                pattern = patterns.get(glyph, ['00100','00100','11111','00100','00100'])
                for y in range(side):
                    for x in range(side):
                        d = ((x-31.5)**2+(y-31.5)**2)**0.5
                        alpha = (150 if d < 28 else 0) if base else 0
                        rgb = (35, 40, 45) if base else (240, 240, 240)
                        if base and 26 < d < 30:
                            alpha = 220
                            rgb = (180, 190, 195)
                        if not base and 12 <= y < 52 and 12 <= x < 52:
                            row = pattern[(y-12)//8]
                            col = (x-12)//8
                            if col < len(row) and row[col] == '1':
                                alpha = 255
                        off = (y*side+x)*4
                        pixels[off:off+4] = bytes((*rgb, alpha))
                header = struct.pack('<31I',124,0x100f,side,side,side*4,0,0,*([0]*11),32,0x41,0,32,0xff,0xff00,0xff0000,0xff000000,0x1000,0,0,0,0)
                path = os.path.join(tmp, name + '.dds')
                with open(path, 'wb') as f:
                    f.write(b'DDS ' + header + pixels)
                overlay[rel] = path
            # The default style resolves these paths instead of legacy names.
            for part, legacy in {
                'btn_normal': 'ui_touch_btn_normal',
                'btn_pressed': 'ui_touch_btn_pressed',
                'btn_active': 'ui_touch_btn_active',
                'stick_ring': 'ui_touch_joystick_ring',
                'btn_normal_gray': 'ui_touch_btn_normal',
                'stick_ring_gray': 'ui_touch_joystick_ring',
            }.items():
                rel = 'textures/ui/touch_styles/standard/' + part + '.dds'
                overlay.setdefault(rel, overlay['textures/ui/' + legacy + '.dds'])
            # Validate generated DDS headers and alpha before writing the IPA.
            for rel, src in overlay.items():
                if os.path.dirname(src) != tmp or not rel.endswith('.dds'):
                    continue
                with open(src, 'rb') as f:
                    raw = f.read()
                if len(raw) != 128 + 64 * 64 * 4 or raw[:4] != b'DDS ':
                    raise RuntimeError('Invalid generated DDS: ' + rel)
                if struct.unpack_from('<I', raw, 104)[0] != 0xff000000:
                    raise RuntimeError('Missing DDS alpha mask: ' + rel)
                alpha = raw[131::4]
                if min(alpha) != 0 or max(alpha) == 0:
                    raise RuntimeError('Invalid DDS alpha pixels: ' + rel)
            port_files = sorted(overlay.items())
            for required_file in ('configs/touch_layout_default.ltx', 'scripts/mobile_adapt.script'):
                if required_file not in overlay:
                    raise RuntimeError('Missing mobile resource: ' + required_file)
            for shader_dir in ('gl', 'gl_r1'):
                if not any(rel.startswith('shaders/' + shader_dir + '/') for rel, _ in port_files):
                    raise RuntimeError('Missing mobile shaders: ' + shader_dir)
        total = sum(os.path.getsize(p) for _, p in files)
        print(f'{a.game}: {len(files)} файлов данных, {total / 2**30:.2f} ГБ; движок {os.path.getsize(exe) / 2**20:.0f} МБ')

        tmp_out = a.out + '.tmp'
        with zipfile.ZipFile(tmp_out, 'w', zipfile.ZIP_DEFLATED, allowZip64=True, compresslevel=9) as z:
            add_bytes(z, app + 'Info.plist', plistlib.dumps(info_plist(a.game, a.version, a.build, a.name, a.code), fmt=plistlib.FMT_XML))
            add_bytes(z, app + 'PkgInfo', b'APPL????')
            add_file(z, app + EXECUTABLE, exe, mode=0o755)
            for name in sorted(os.listdir(icons)):
                if name.endswith('.png'):
                    add_file(z, app + name, os.path.join(icons, name), compress=False)
            add_bytes(z, app + 'Data/ios_args.txt', (GAMES[a.game]['args'] + '\n').encode())
            for rel, src in port_files:
                if rel.startswith('configs/text/') and rel.endswith('.xml'):
                    with open(src, 'rb') as f:
                        raw = f.read()
                    try:
                        decoded = raw.decode('utf-8-sig')
                    except UnicodeDecodeError:
                        add_bytes(z, app + 'PortData/gamedata/' + rel, raw)
                    else:
                        import re
                        match = re.search(r'encoding=["\']([^"\']+)["\']', decoded[:200], re.I)
                        encoding = match.group(1) if match else 'utf-8'
                        add_bytes(z, app + 'PortData/gamedata/' + rel, decoded.encode(encoding, errors='xmlcharrefreplace'))
                else:
                    add_file(z, app + 'PortData/gamedata/' + rel, src)
            if port_files:
                add_file(z, app + 'PortData/fsgame.ltx', os.path.join(HERE, '..', 'res', 'fsgame.ltx'))
            done = 0
            for i, (rel, src) in enumerate(files):
                # Сжимается всё: и архивы игры (у полного APK ЧН deflate дал 3,25 ГБ из 5,1).
                big_archive = os.path.getsize(src) > (64 << 20)
                add_file(z, app + 'Data/' + rel, src)
                done += os.path.getsize(src)
                if i % 500 == 0 or big_archive:
                    print(f'  {done / 2**30:5.2f} / {total / 2**30:.2f} ГБ  {rel}', flush=True)
        with zipfile.ZipFile(tmp_out) as z:
            required = [app + 'Info.plist', app + EXECUTABLE, app + 'Data/ios_args.txt']
            if not a.no_data:
                required.append(app + 'Data/fsgame.ltx')
            if port_files:
                required.append(app + 'PortData/fsgame.ltx')
                required.extend(app + 'PortData/gamedata/' + rel for rel, _ in port_files if os.path.getsize(_) > 0)
            for entry in required:
                if z.getinfo(entry).file_size == 0:
                    raise RuntimeError('Empty IPA entry: ' + entry)
        os.replace(tmp_out, a.out)
    print(f'готово: {a.out} ({os.path.getsize(a.out) / 2**30:.2f} ГБ)')


if __name__ == '__main__':
    main()
