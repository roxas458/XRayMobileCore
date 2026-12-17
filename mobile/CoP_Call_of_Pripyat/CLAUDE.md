# S.T.A.L.K.E.R.: Call of Pripyat Mobile — Android port

Branch `android-cop`, worktree `~/xray-cop`. Sibling of Clear Sky Mobile
(branch `android-port`, worktree `~/xray-16`). Both branches share one git
object store, so shared fixes move between them with `git cherry-pick`.
Communicate with the user in English.

## Goal

Android arm64 port of Call of Pripyat on OpenXRay, package
`app.stalker.callofpripyat`, built on the Android/Vulkan/touch/network work
done for Clear Sky Mobile. CoP is OpenXRay's native game mode (`-cop`).

## Layout

- Game data (source): `E:\S.T.A.L.K.E.R. Call of Pripyat` (retail 1.6.02
  archives; `UEgamedata\` = unpacked copy for reading/diffing).
- Device data: `/sdcard/Android/data/app.stalker.callofpripyat/files`
  (resources, levels, mp, patches, `localization/<lang>/x<lang>.db` plus
  `base_sounds.db`/`xefis_movies.db`, `fsgame.ltx`, `gamedata/` from
  `android/tools/push-gamedata.sh`).
- Player data / mods: `/sdcard/STALKER Call of Pripyat` (XR_USER_ROOT).
- Assets kept outside git: `~/cop_assets/gamedata` (touch button textures).

## Build (WSL only)

    cd ~/xray-cop
    export ANDROID_NDK_HOME=$HOME/toolchains/android-ndk-r27d
    export XRAY_ANDROID_DEPS_DIR=$HOME/.cache/openxray-android-deps-cop
    bash android/configure.sh          # once per tree
    ninja -C build-android             # then grep " error:" in the output
    bash android/prepare.sh            # never skip: else stale code in the APK
    cd android && ./gradlew assembleDebug -q
    bash android/tools/push-gamedata.sh -s <ip:port> -x ~/cop_assets/gamedata

## Rules

- Android-only code behind `XR_PLATFORM_ANDROID` / `USE_VK` (`VULKAN` in
  shaders). Linux and Windows builds must keep working.
- `xrGame` only with a clear technical reason.
- Every change that is not CoP-specific is evaluated for Clear Sky Mobile
  too; record propagation in `PROGRESS_COP.md`.
- Normal renderers keep full quality; cuts/frame generation only in
  `renderer_vk_lite`. Native resolution, no FPS cap, recoil untouched.
- Verify on the POCO Pad M1 before calling anything done.
