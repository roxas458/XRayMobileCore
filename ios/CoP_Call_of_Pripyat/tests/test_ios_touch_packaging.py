#!/usr/bin/env python3
"""Host regressions for the engine-only IPA resource overlay."""
import os
import plistlib
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'ios'))
from touch_assets import complete_touch_assets, make_texture, usable_touch_texture, validate_generated


class TouchPackagingTests(unittest.TestCase):
    def test_dds_coverage_and_states(self):
        with tempfile.TemporaryDirectory() as temp:
            overlay = {}
            complete_touch_assets(overlay, ROOT / 'src/xrGame/HUDManager.cpp', temp)
            self.assertGreaterEqual(len(overlay), 80)
            for path in overlay.values():
                validate_generated(Path(path).read_bytes())
            for key in ('wheel', 'wheel_gray', 'btn_normal_gray', 'stick_ring_gray'):
                self.assertIn('textures/ui/touch_styles/standard/' + key + '.dds', overlay)
            self.assertNotEqual(make_texture('ui_touch_btn_pressed'), make_texture('ui_touch_btn_active'))
            self.assertNotEqual(make_texture('ui_touch_ic_crouch'), make_texture('ui_touch_ic_crouch_low'))
            self.assertNotEqual(make_texture('ui_weapon_wheel'), make_texture('ui_weapon_wheel', True))

    def test_preserve_valid_and_replace_invalid(self):
        with tempfile.TemporaryDirectory() as temp:
            good = Path(temp) / 'good.dds'
            good.write_bytes(make_texture('ui_touch_ic_jump'))
            bad = Path(temp) / 'bad.dds'
            bad.write_bytes(b'DDS truncated')
            overlay = {'textures/ui/ui_touch_ic_jump.dds': str(good),
                       'textures/ui/ui_touch_ic_pause.dds': str(bad)}
            complete_touch_assets(overlay, ROOT / 'src/xrGame/HUDManager.cpp', temp)
            self.assertEqual(overlay['textures/ui/ui_touch_ic_jump.dds'], str(good))
            self.assertNotEqual(overlay['textures/ui/ui_touch_ic_pause.dds'], str(bad))
            self.assertTrue(usable_touch_texture(overlay['textures/ui/ui_touch_ic_pause.dds']))
            self.assertEqual(bad.read_bytes(), b'DDS truncated')

    def test_engine_only_ipa_layout(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / 'ios').mkdir()
            (root / 'src/xrGame').mkdir(parents=True)
            for name in ('package_ipa.py','touch_assets.py'):
                shutil.copyfile(ROOT / 'ios' / name, root / 'ios' / name)
            shutil.copyfile(ROOT / 'src/xrGame/HUDManager.cpp', root / 'src/xrGame/HUDManager.cpp')
            for rel, data in {
                'android/gamedata/configs/touch_layout_default.ltx': b'[touch]\n',
                'android/gamedata/scripts/mobile_adapt.script': b'-- fixture\n',
                'res/gamedata/shaders/gl/test': b'test',
                'res/gamedata/shaders/gl_r1/test': b'test',
                'res/fsgame.ltx': b'test',
                'engine': b'fake executable for packaging regression only',
            }.items():
                path = root / rel
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            (root / 'icons').mkdir()
            out = root / 'test.ipa'
            subprocess.run([sys.executable, str(root / 'ios/package_ipa.py'), 'cop',
                            str(root / 'engine'), str(root), str(out), '--no-data',
                            '--version','0.1.0','--icons',str(root / 'icons'),
                            '--strip','/usr/bin/true'],
                           env={**os.environ,'IOS_STAMP_SDK':'preserve'}, check=True)
            with zipfile.ZipFile(out) as archive:
                self.assertIsNone(archive.testzip())
                prefix = 'Payload/StalkerMobile.app/'
                plist = plistlib.loads(archive.read(prefix + 'Info.plist'))
                self.assertEqual(plist['CFBundleShortVersionString'], '0.1.0')
                self.assertEqual(archive.read(prefix + 'Data/ios_args.txt'), b'-cop -nointro -nosplash\n')
                self.assertFalse(any(x.startswith(prefix + 'Data/gamedata') for x in archive.namelist()))
                textures = [x for x in archive.namelist() if '/textures/ui/' in x]
                self.assertGreaterEqual(len(textures), 80)
                self.assertEqual(len(set(archive.namelist())), len(archive.namelist()))
                for path in textures:
                    validate_generated(archive.read(path))


if __name__ == '__main__':
    unittest.main(verbosity=2)
