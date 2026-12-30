# XRayMobileCore 0.1.0 — iOS Runtime & Touch Stabilization

## Changes
- Release uses `LUABIND_NO_EXCEPTIONS`: reader methods must not throw native
  exceptions through LuaBind. Reader userdata remains the same class, but methods
  are direct Lua callbacks with bounds/type checking and recoverable Lua errors.
- String reads copy the validated bytes into Lua before advancing; invalid offset,
  count, range and missing terminator do not move the cursor.
- A small startup self-test exercises the actual userdata and protected calls.
  The two intentional bounds diagnostics before its success line are expected.
- Stock sound-theme serialization uses a stable sorted key order for both
  saving and loading, without changing the existing record format. Looped sound
  classes write no phrase records. Preflight parsing is read-only; old unordered
  blocks are recovered only when one candidate matches record counts and marker.
  Unsupported/corrupt blocks are rejected rather than guessing offsets.
  This is not a guarantee of PC/mod save compatibility. New saves are recommended.
- The engine-only IPA generates original accessible labeled fallbacks for missing
  or unusable mobile DDS resources, including the weapon wheel and all standard
  style state/tint entries. Valid bundled assets are kept. Missing selected style
  assets fall back to standard at shader creation. BGRA8 uses the existing Vulkan
  format mapping, with no ASTC conversion of these UI textures.
- No changes to the world renderer, render quality settings, audio backend,
  bundle identifier, saved-game directories, or upstream licenses.

## Host regression commands
From the iOS engine root:
```sh
python3 tests/test_ios_touch_packaging.py
luajit tests/test_ios_sound_save.lua
```
The packaging test builds an archive with a synthetic executable and fixtures,
not game data. The Lua tests cover new save order, legacy ordering, truncated data
and restoration of the iterator after an error.

## Device verification
After a successful hosted ARM64 IPA build, install over the previous app using
the same signing identity/bundle ID if possible. Back up GameData if needed.
1. Verify the log contains `Lua reader runtime self-test passed`.
2. Verify icons, press/active states, joystick, wheel, color tint and selected
   style, including after app relaunch.
3. Start a new game; create a manual save, quicksave and autosave.
4. Reload each immediately, after death, after changing location and after
   relaunching the app. Capture the full log for any reader or sound block error.
5. Compare frame rate and visuals with the preceding tested build.

Actual iPhone/MoltenVK rendering and full savegame reloads require device testing.
