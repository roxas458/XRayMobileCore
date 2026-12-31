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
    Payload/StalkerMobile.app/PortData/gamedata/... engine-owned mobile overlay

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


def validate_game_data(game, root):
    """Fail early when the selected retail game-data folder is incomplete."""
    if game == 'cop':
        required = [
            'fsgame.ltx', 'resources/configs.db',
            'resources/resources.db0', 'resources/resources.db1', 'resources/resources.db2',
            'resources/resources.db3', 'resources/resources.db4',
            'levels/levels.db0', 'levels/levels.db1', 'patches/xpatch_02.db',
        ]
    elif game == 'cs':
        # Accept both the compact GOG layout and the full Steam patch chain.
        # When intermediate Steam archives are present, validate the full set;
        # walk_data() then keeps every archive from the player's installation.
        required = [
            'fsgame.ltx', 'resources/configs.db',
            'resources/resources.db0', 'resources/resources.db1', 'resources/resources.db2',
            'levels/levels.db0', 'levels/levels.db1', 'levels/levels.db2',
        ]
    else:
        required = ['fsgame.ltx']
        required.extend('gamedata.db' + suffix for suffix in ('a', 'b', 'c', 'd'))

    missing = []
    for relative in required:
        path = os.path.join(root, *relative.split('/'))
        if not os.path.isfile(path) or os.path.getsize(path) == 0:
            missing.append(relative)

    if game == 'soc':
        numbered = [
            os.path.join(root, 'gamedata.db%d' % index)
            for index in range(10)
        ]
        present = sum(os.path.isfile(path) and os.path.getsize(path) > 0 for path in numbered)
        if present < 9:
            missing.append('gamedata.db0-db9 (at least 9 numbered archives; found %d)' % present)

    if game == 'cs':
        patches = os.path.join(root, 'patches')
        usable_patches = set()
        if os.path.isdir(patches):
            for name in os.listdir(patches):
                lower = name.lower()
                path = os.path.join(patches, name)
                if (lower.endswith('.db') and os.path.isfile(path)
                        and os.path.getsize(path) > 0):
                    usable_patches.add(lower)

        def has_patch(prefix):
            return any(name.startswith(prefix) for name in usable_patches)

        intermediate_prefixes = (
            'xpatch_03', 'xpatch_04', 'xpatch_05', 'xpatch_07', 'xpatch_08',
        )
        has_intermediate_chain = any(has_patch(prefix) for prefix in intermediate_prefixes)

        if not has_patch('xpatch_10'):
            missing.append('patches/xpatch_10*.db (final 1.5.10 archive)')

        # GOG may contain only the consolidated final archive. If any Steam/
        # retail intermediate is present, require the complete patch chain so
        # a partially copied GameData folder is not mistaken for a valid install.
        if has_intermediate_chain:
            for prefix in intermediate_prefixes:
                if not has_patch(prefix):
                    missing.append('patches/%s*.db (incomplete 1.5.10 Steam patch chain)' % prefix)

    if game in ('cop', 'cs'):
        localization = os.path.join(root, 'localization')
        has_localization = False
        if os.path.isdir(localization):
            for directory, _subdirs, names in os.walk(localization, followlinks=True):
                if any(
                    name.lower().endswith('.db')
                    and os.path.isfile(os.path.join(directory, name))
                    and os.path.getsize(os.path.join(directory, name)) > 0
                    for name in names
                ):
                    has_localization = True
                    break
        if not has_localization:
            missing.append('localization/<language>/*.db')

    if missing:
        version = {'cop': 'Call of Pripyat 1.6.02', 'cs': 'Clear Sky 1.5.10',
                   'soc': 'Shadow of Chernobyl 1.0006'}[game]
        raise SystemExit('Incomplete %s game data in %s. Missing or empty:\n  %s' %
                         (version, root, '\n  '.join(missing)))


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
                    help='только движок: оригинальные данные будут лежать в Files / Documents/GameData')
    ap.add_argument('--strip', default=os.path.expanduser('~/ios/llvm/bin/llvm-strip'))
    a = ap.parse_args()

    if not a.no_data and not os.path.isfile(os.path.join(a.data, 'fsgame.ltx')):
        sys.exit(f'нет {a.data}/fsgame.ltx -- это не папка данных игры')
    if not a.no_data:
        validate_game_data(a.game, a.data)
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

        # Keep the player's original game archives untouched. Port scripts, touch
        # layout, fallback UI textures and mobile shaders live in PortData and are
        # mounted over the selected GameData folder by ios_platform.mm at launch.
        overlay = dict(walk_data(os.path.join(HERE, '..', 'res', 'gamedata')))
        overlay.update(walk_data(os.path.join(HERE, '..', 'android', 'gamedata')))
        game_overlay = {'soc': 'gamedata_soc', 'cs': 'gamedata_cs'}.get(a.game)
        if game_overlay:
            overlay.update(walk_data(os.path.join(HERE, '..', 'android', game_overlay)))
        from touch_assets import complete_touch_assets
        complete_touch_assets(overlay, os.path.join(HERE, '..', 'src', 'xrGame', 'HUDManager.cpp'), tmp)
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
