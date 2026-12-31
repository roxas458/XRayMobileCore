#!/usr/bin/env python3
"""iOS regressions for game identity, archive packaging, and generated touch assets."""
import importlib.util
import os
import random
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(os.environ["XRAY_GAME_ROOT"]).resolve()
REPO = ROOT.parent.parent
GAME = os.environ["XRAY_GAME"]
EXPECTED_ARGS = f"-{GAME} -nointro -nosplash\n".encode("ascii")

sys.path.insert(0, str(ROOT / "ios"))
from touch_assets import _blend_pixel, validate_generated


class IOSMobileRegressionTests(unittest.TestCase):
    def test_game_resolver_prefers_embedded_args(self):
        source = (ROOT / "src/xrEngine/ios_platform.mm").read_text(encoding="utf-8")
        start = source.index("NSString* ping_game()")
        end = source.index("NSString* ping_install_id()", start)
        resolver = source[start:end]
        self.assertLess(resolver.index("NSString* args ="), resolver.index('objectForInfoDictionaryKey:@"CFBundleDisplayName"'))
        self.assertLess(resolver.index('objectForInfoDictionaryKey:@"CFBundleDisplayName"'), resolver.index("NSString* b ="))
        self.assertIn(f'if ([tok isEqualToString:@"-{GAME}"])', resolver)

    def test_unknown_game_build_is_rejected(self):
        source = (ROOT / "src/xrEngine/ios_platform.mm").read_text(encoding="utf-8")
        self.assertIn('if (![gameCode isEqualToString:@"cs"]', source)
        self.assertIn("cannot identify game build", source)
        self.assertIn("Reinstall the correct game IPA", source)

    def test_reports_use_embedded_game_identity(self):
        source = (ROOT / "src/xrEngine/ios_report.mm").read_text(encoding="utf-8")
        start = source.index("NSString* game_key()")
        end = source.index("NSString* device_model()", start)
        resolver = source[start:end]
        self.assertLess(resolver.index("NSString* args ="), resolver.index('objectForInfoDictionaryKey:@"CFBundleDisplayName"'))
        self.assertLess(resolver.index('objectForInfoDictionaryKey:@"CFBundleDisplayName"'), resolver.index("NSString* b ="))
        self.assertIn('return @"unknown";', resolver)

    def test_workflow_uses_compatibility_sdk_marker(self):
        workflow = REPO / ".github/workflows" / {
            "cop": "ios-hosted-cop.yml",
            "cs": "ios-hosted-cs.yml",
            "soc": "ios-hosted-soc.yml",
        }[GAME]
        content = workflow.read_text(encoding="utf-8")
        self.assertIn('if [ "$sdk_major" -ge 27 ]', content)
        self.assertIn("stamp_sdk=preserve", content)
        self.assertIn("stamp_sdk=26.0", content)
        self.assertIn('IOS_STAMP_SDK="$stamp_sdk" IOS_SDK_VERSION="$sdk_version"', content)

    def test_resource_mount_checks_and_preserves_existing_gamedata(self):
        source = (ROOT / "src/xrEngine/ios_platform.mm").read_text(encoding="utf-8")
        self.assertIn("lstat(path.fileSystemRepresentation", source)
        self.assertIn("rename(merged.fileSystemRepresentation, backup.fileSystemRepresentation)", source)
        self.assertIn("resourceLinkFailures", source)
        self.assertIn("fatal_error_and_exit", source)
        self.assertIn("PortData/gamedata is missing", source)
        self.assertIn("S_ISLNK(existingMountStat.st_mode)", source)
        self.assertIn("unlink(merged.fileSystemRepresentation)", source)
        self.assertIn("[sources addObject:port];", source)
        self.assertLess(source.index("[sources addObject:port];"), source.index("for (NSString* source in sources)"))
        self.assertIn("hasShaderSource", source)

    def test_clear_sky_steam_and_gog_1510_archive_layout(self):
        cs_platform = (REPO / "ios/CS_Clear_Sky/src/xrEngine/ios_platform.mm").read_text(encoding="utf-8")
        self.assertIn("requireClearSkyPatch10", cs_platform)
        self.assertIn("BOOL (^hasPatch)(NSString*)", cs_platform)
        self.assertIn("[lower hasPrefix:prefix]", cs_platform)
        self.assertIn('if (!hasPatch(@"xpatch_10"))', cs_platform)
        self.assertIn("requireClearSkyPatch10 = YES;", cs_platform)
        for suffix in ("04", "05", "07", "08"):
            self.assertNotIn('@"patches/xpatch_' + suffix + '.db"', cs_platform)

        package_paths = [
            REPO / "ios/CS_Clear_Sky/ios/package_ipa.py",
            REPO / "ios/CoP_Call_of_Pripyat/ios/package_ipa.py",
            REPO / "ios/SoC_Shadow_of_Chernobyl/ios/package_ipa.py",
        ]
        layouts = {
            # GOG installs can expose the final 1.5.10 patch without Steam's
            # separate incremental archives.
            "GOG": ("xpatch_10.db",),
            # Steam's depot contains the complete historical patch chain.
            "Steam": (
                "xpatch_03_steam.db", "xpatch_04.db", "xpatch_05.db",
                "xpatch_07.db", "xpatch_08.db", "xpatch_10.db",
            ),
        }

        for index, package_path in enumerate(package_paths):
            spec = importlib.util.spec_from_file_location(
                "package_ipa_storefront_test_%d" % index, package_path
            )
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)

            # Call of Pripyat 1.6.02 uses the same retail archive set in both
            # storefronts; Shadow of Chernobyl 1.0006 may number its nine base
            # archives db0-db8 or db1-db9. Both layouts must be accepted.
            cop_files = [
                "fsgame.ltx", "resources/configs.db",
                "resources/resources.db0", "resources/resources.db1",
                "resources/resources.db2", "resources/resources.db3",
                "resources/resources.db4", "levels/levels.db0",
                "levels/levels.db1", "patches/xpatch_02.db", "localization/russian.db",
            ]
            soc_alpha = ["gamedata.db" + suffix for suffix in ("a", "b", "c", "d")]
            soc_numbered = {
                "GOG": ["gamedata.db%d" % number for number in range(0, 9)],
                "Steam": ["gamedata.db%d" % number for number in range(1, 10)],
            }
            for storefront in ("GOG", "Steam"):
                for game, relative_files in (
                    ("cop", cop_files),
                    ("soc", ["fsgame.ltx"] + soc_alpha + soc_numbered[storefront]),
                ):
                    with self.subTest(package=package_path.parent.parent.name,
                                      storefront=storefront, game=game):
                        with tempfile.TemporaryDirectory() as temp:
                            root = Path(temp)
                            for relative in relative_files:
                                fixture = root / relative
                                fixture.parent.mkdir(parents=True, exist_ok=True)
                                fixture.write_bytes(b"fixture")
                            module.validate_game_data(game, root)

            for storefront, patch_archives in layouts.items():
                with self.subTest(package=package_path.parent.parent.name, storefront=storefront, game="cs"):
                    with tempfile.TemporaryDirectory() as temp:
                        root = Path(temp)
                        required = [
                            "fsgame.ltx", "resources/configs.db",
                            "resources/resources.db0", "resources/resources.db1", "resources/resources.db2",
                            "levels/levels.db0", "levels/levels.db1", "levels/levels.db2",
                            "localization/russian.db",
                        ]
                        required.extend("patches/" + name for name in patch_archives)
                        for relative in required:
                            fixture = root / relative
                            fixture.parent.mkdir(parents=True, exist_ok=True)
                            fixture.write_bytes(b"fixture")

                        module.validate_game_data("cs", root)

                        # Packaging must preserve every patch archive present in
                        # either storefront's installation, not just xpatch_10.
                        packaged_paths = {relative for relative, _ in module.walk_data(root)}
                        for name in patch_archives:
                            self.assertIn("patches/" + name, packaged_paths)

                        if storefront == "GOG":
                            (root / "patches/xpatch_10.db").unlink()
                            with self.assertRaises(SystemExit) as error:
                                module.validate_game_data("cs", root)
                            self.assertIn("xpatch_10", str(error.exception))
                        else:
                            # A Steam-style folder with one intermediate patch
                            # removed must fail instead of passing on xpatch_10.
                            (root / "patches/xpatch_05.db").unlink()
                            with self.assertRaises(SystemExit) as error:
                                module.validate_game_data("cs", root)
                            self.assertIn("xpatch_05", str(error.exception))

    def test_alpha_blending_never_overflows_bgra8(self):
        rng = random.Random(20261231)
        for _ in range(12000):
            pixels = bytearray(rng.randrange(256) for _ in range(4))
            rgba = tuple(rng.randrange(256) for _ in range(4))
            _blend_pixel(pixels, 1, 0, 0, rgba)
            self.assertEqual(len(pixels), 4)
            self.assertTrue(all(0 <= channel <= 255 for channel in pixels))

    def test_engine_only_ipa_contains_game_identity_and_portdata(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "ios").mkdir()
            (root / "src/xrGame").mkdir(parents=True)
            for name in ("package_ipa.py", "touch_assets.py"):
                shutil.copyfile(ROOT / "ios" / name, root / "ios" / name)
            shutil.copyfile(ROOT / "src/xrGame/HUDManager.cpp", root / "src/xrGame/HUDManager.cpp")

            fixtures = {
                "android/gamedata/configs/touch_layout_default.ltx": "[touch]\n".encode(),
                "android/gamedata/scripts/mobile_adapt.script": "-- fixture\n".encode(),
                "res/gamedata/shaders/gl/test": b"gl",
                "res/gamedata/shaders/gl_r1/test": b"gl_r1",
                "res/fsgame.ltx": b"test",
                "engine": b"fake executable for packaging regression only",
            }
            for rel, data in fixtures.items():
                path = root / rel
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            icons = root / "icons"
            icons.mkdir()
            out = root / "test.ipa"

            subprocess.run(
                [
                    sys.executable, str(root / "ios/package_ipa.py"), GAME,
                    str(root / "engine"), str(root), str(out), "--no-data",
                    "--version", "0.1.0", "--icons", str(icons),
                    "--strip", "/usr/bin/true",
                ],
                env={**os.environ, "IOS_STAMP_SDK": "preserve"},
                check=True,
                capture_output=True,
                text=True,
            )

            with zipfile.ZipFile(out) as archive:
                self.assertIsNone(archive.testzip())
                prefix = "Payload/StalkerMobile.app/"
                self.assertEqual(archive.read(prefix + "Data/ios_args.txt"), EXPECTED_ARGS)
                self.assertIn(prefix + "PortData/fsgame.ltx", archive.namelist())
                self.assertIn(prefix + "PortData/gamedata/shaders/gl/test", archive.namelist())
                self.assertIn(prefix + "PortData/gamedata/shaders/gl_r1/test", archive.namelist())
                self.assertFalse(any(x.startswith(prefix + "Data/gamedata") for x in archive.namelist()))
                textures = [x for x in archive.namelist() if "/textures/ui/" in x]
                self.assertGreaterEqual(len(textures), 80)
                self.assertEqual(len(set(archive.namelist())), len(archive.namelist()))
                for path in textures:
                    validate_generated(archive.read(path))


if __name__ == "__main__":
    unittest.main(verbosity=2)
