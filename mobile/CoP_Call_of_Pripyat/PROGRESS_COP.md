# Call of Pripyat Mobile — progress log

Factual log of decisions and results. Clear Sky Mobile's own log is
`PROGRESS.md` (inherited from branch `android-port`, kept for reference).

## 2026-10-05 — project start: reconnaissance and baseline

### Reconnaissance (details: MIGRATION_MAP.md in the Windows project folder)
- OpenXRay is one engine for SoC/CS/CoP; CoP is its default mode. The CS port
  (branch `android-port`, 416 commits over upstream `dev` 29030f81b) only
  forces CS with `-cs` in `MainActivity.getArguments()`.
- CoP data: `E:\S.T.A.L.K.E.R. Call of Pripyat`, retail 1.6.02
  (`xpatch_02.db`). PC OpenXRay there is dev `d4979c2bc` (2026-09-30), newer
  than our base.
- Every script the port's `mobile_adapt` hook wraps exists in CoP with the same
  structure. The CS UI overlays (`android/gamedata/ui_overlay`) are CS HUD
  coordinates; not used for CoP.
- CS R1 shaders are a newer revision than CoP's (extra detail passes); `gl_r1`
  is a superset — to be verified on device.

### Decision: tree structure
User chose (2026-10-05): branch `android-cop` from `android-port` HEAD
(5d65475d4, tag `backup/2026-10-05-cop-fork-point`), worktree `~/xray-cop`.
Reason: same engine, shared history makes cross-project cherry-picks trivial,
separate tree/build dir/deps dir avoid collisions with parallel CS sessions.

### Changes on `android-cop`
1. Package `app.stalker.callofpripyat`, label "S.T.A.L.K.E.R. Call of Pripyat",
   Kotlin package moved, `-cs` replaced by `-cop`.
2. **Paths no longer hardcoded in native code** (shared fix):
   - `AndroidOverride.cpp`: app files dir from `XRAY_APP_PATH` instead of
     `/storage/emulated/0/Android/data/org.openxray.clearsky/files/`;
   - `LocatorAPI.cpp android_mods_root`: player folder from `XR_USER_ROOT`
     (set by `MainActivity` = `/sdcard/STALKER Call of Pripyat`) instead of
     `/storage/emulated/0/STALKER Clear Sky/`.
   Cross-project: applies to CS unchanged (CS MainActivity would publish
   `XR_USER_ROOT` = "STALKER Clear Sky"). **Not yet propagated.**
3. CS-only workarounds in upstream CoP gamedata reverted on this branch:
   `res/gamedata/scripts/ui_mm_opt_sound.script` removed (CoP's own page from
   its archives is the right one), `ui_mm_opt*.xml` texture swap reverted
   (`ui_inGame2_servers_list_button` exists in CoP). Game-specific; stays on
   `android-port` as is.
4. `android/configure.sh` — pins the CMake options. Found the hard way: a
   configure without `BUILD_SHARED_LIBS=OFF` built fine, but `libmain.so` was a
   stub and the APK would have had no engine. `prepare.sh` now refuses a
   `libmain.so` under 20 MB. Cross-project: both are game-independent and
   apply to CS. **Not yet propagated.**
5. `android/tools/push-gamedata.sh` — deploys `res/gamedata` + the mobile layer
   (scripts, touch UI XML, cp1251/cp1252 texts) + optional out-of-git assets,
   for any package (`-p`). CS equivalent was `push-touch-options.sh` (mobile
   layer only). Cross-project: usable for CS with `-p org.openxray.clearsky`,
   but CS must NOT get `res/gamedata/scripts` (CoP scripts) — needs a CS mode
   before propagating.

### Build environment
- Separate FetchContent deps dir `~/.cache/openxray-android-deps-cop`
  (copy of the CS one with only `*-src` kept): the deps' build dirs live there,
  so a shared dir would collide with parallel CS builds.
- Submodules of the worktree point at the CS checkout's local copies (luabind
  has a local commit that is not on GitHub).

### Device data (tablet, 2026-10-05)
Pushed to `/sdcard/Android/data/app.stalker.callofpripyat/files`: fsgame.ltx
(retail), resources (6), levels (2), patches/xpatch_02.db, mp (20),
localization: base_sounds.db, xefis_movies.db, rus/eng/fra/ger/ita/spa/ukr.
39 files, 6.04 GB, sizes verified against the source. `xpatch_openxray_plus.db`
deliberately not pushed: its content is OpenXRay's `res/gamedata`, which comes
from the repo instead. Touch textures (65 game-independent `ui_touch_*`,
weapon wheel) copied from the CS device install into `~/cop_assets` (not in
git yet; CS-only `ui_load.dds`, `ui_hud_bleeding.dds`, intro videos excluded).

### First build (2026-10-05)
- `ninja -C build-android`: 2301/2301, no `error:`. `libmain.so` 541 MB
  unstripped, 61 MB stripped (CS: 64 MB). APK `app-debug.apk` 73 MB, package
  `app.stalker.callofpripyat`, label "S.T.A.L.K.E.R. Call of Pripyat";
  `lib/arm64-v8a/libmain.so` in the APK has the same SHA-256 as the fresh build
  (44b54bf4...). Backup: `~/apk_backups/cop-2026-10-05-baseline1.apk`.
- **Install not done yet:** HyperOS refuses an adb install of a *new* package
  (`INSTALL_FAILED_USER_RESTRICTED`) unless the owner confirms the on-screen
  security prompt; it closes by itself after a few seconds. Needs the user at
  the tablet. (CS never hit this: its installs were updates.)
- Install done 2026-10-06 after the user confirmed the HyperOS prompt.

## 2026-10-06 — first launch on the POCO Pad M1: baseline reached

Tested on the tablet (build with libmain SHA-256 d0b7ed00...):
- Main menu (Russian), "ver. 1.6.02 Mobile" (mobile_adapt hook works on CoP's
  own ui_main_menu.script), 32 archives mounted, 7 languages detected, all 7
  Vulkan renderers listed. Touch works in menus.
- `renderer_vk_r1` set as on the CS tablet (live console + cfg_save, stored in
  the new user.ltx as the player's choice), vid_mode 2560x1600 (120Hz).
- New game (Stalker) -> Zaton loads (~15 s), CoP loading screen, opening intro
  with subtitles, gameplay with CoP HUD and the port's touch buttons.
- `save cop_test_baseline` / `load cop_test_baseline`: saved, 11112 objects
  loaded, in sync ~8 s. (Test save left in the CoP install.)
- user.ltx checked afterwards: no touch_log / time_factor persisted.

Fixes found on the way:
1. **Data dir created before install** (`mkdir` from adb): the app could read
   fsgame.ltx but saw 0 archives and could not write `_appdata_`. Fixed on the
   device by letting the app create its dir and moving the data in. Procedure
   for next time: install first, launch once, then push. Not a code issue.
2. **R1: `Shader 'hud\font' not found` -> fatal (`Can't find stub_default.s`).**
   Clear Sky takes `hud\font` from shaders.xr; Call of Pripyat draws fonts
   with a `hud_font.s` script, which gl_r1 (translated from CS's R1) never had.
   Added gl_r1/hud_font.s (r1_tl + hud_font) and a gl_r1-style hud_font.ps
   (the old file was an unbuildable copy of gl/hud_font.ps: p_TL.h is not in
   gl_r1). Font atlas read as .r, as in the GL set. Checked with glslc (val.py
   against ~/xray-cop) and on the device. Game-specific (harmless for CS).
   Still missing from gl_r1 vs CoP r1: postprocess_cm.s, postprocess_dcm.s
   (colour mapping; R1 reports `color_mapping: unavailable`, so unused now).
3. **"Press any key" after loading could not be dismissed by touch.** CoP's
   `game_loaded` sequence runs in CGamePersistent::m_intro; the port kept touch
   in interface mode only for g_tutorial/g_tutorial2, so a tap became camera
   look. CDialogHolder::UpdateCursorVisibility now includes that sequencer
   (Android-only accessor). Cross-project: CS shows no such screen, but its
   logo/intro sequences also run there; the change is safe for CS and should
   be cherry-picked. **Not yet propagated.**

Open issues found (not fixed yet):
- Touch layout is CS's default: three buttons show the backpack icon; CoP's
  native quick-slot bar sits where the CS layout puts the stick zone.
- Live console (`android_cmd.txt`) is only watched if the file exists at
  startup, although the comment says otherwise. Shared bug (CS too).
- Leftover empty folder `/sdcard/Android/data/cop_tmp` (cannot be removed by
  shell or app; harmless).

Not tested yet: other renderers, MSAA, touch editor, options tabs, PDA,
inventory/trade/upgrades, level transitions, HOME/resume, memory, network.

## 2026-10-06 — Options crash, double-loaded texts

User decisions: the menu's first tap moves the selection bar and the second
presses the button — intended, not a bug. Touch layout: not to be changed now
(the user will do it later).

1. **Options crashed** (main menu -> Options): fatal `XML node not found: frame,
   ui\ui_mm_opt_16.xml`. Cause: the port's `ui_mm_opt_touch.script` did
   `xml:InitFrame("frame", self)`. Clear Sky's options markup (from CS's own
   archives — the CS device never gets the repo's ui_mm_opt*.xml) has a
   top-level `frame`; Call of Pripyat's markup does not, and CoP's own tab
   scripts have that line commented out. Removed on this branch (game-specific;
   CS keeps it). Verified on the tablet: Options opens; Video, Advanced,
   Sound (CoP's original page), Game, Controls (mobile sub-tab) all open; left
   with Cancel.
2. **Texts loaded twice:** StringTable read every text file in a parallel
   pass and then `ui_st_touch.xml` again, last, so the port's strings override
   the game's ("Exit to Windows" -> "Exit game"). The second read logged all
   122 port strings (124 lines) as duplicates. Now the port file is skipped in
   the parallel pass and read once, last; deliberate overrides on Android (the
   port file, the chosen text language over another) are not logged as
   duplicates. `override_existing` defaults to true, so the log condition is
   limited to those two cases — other duplicates and desktop builds behave as
   before. Verified on the tablet: 0 duplicate lines, "Выйти из игры" still
   overrides, mobile options strings present. Cross-project: same code in CS,
   same 124 warnings there. **Not yet propagated.**

Open (reported, not fixed): the Game tab — the port's added options (text
language, voice language, autosave 5 min, FPS counter, mods) are placed at
Clear Sky positions and overlap CoP's own options (Language, Interface style,
FOV, HUD FOV). CoP/OpenXRay already has a "Language" option there.

## 2026-10-06 — Controls page and touch editor in CoP style, HUD fixes, icon

1. **Options > Controls (mobile page)** rebuilt in the Call of Pripyat options
   style: everything inside tab_size (it ran past the right edge), grey text,
   CoP textures (ui_inGame2_button, ui_inGame2_checkbox, ui_inGame2_edit_box_1,
   servers_list header strip); checkbox captions are separate statics that wrap.
   The "Mobile controls" button on CoP's keyboard page sat on CoP's own two
   bottom buttons -> moved next to "Invert mouse". Verified on the tablet.
2. **Touch editor panel**: ui_inGame2_message_box background, CoP dialog buttons
   (ui_inGame2_Mp_bigbuttone, grey, disabled state), CoP edit boxes and
   checkboxes, grey list. Positions unchanged (buttons 8 units thinner).
3. **Editor zones for CoP's minimap and HUD** (xr_input_touch.cpp; Clear Sky
   values unchanged behind ClearSkyMode): minimap -- right 0.13 W + 0.135 H,
   bottom 0.285 H (CoP sizes it by screen height: square of 0.30 H centred at
   0.1125 W / 0.15 H, plus the counter box); HUD -- 0.815 W / 0.82 H to the
   screen edges (hud_states:back is 841..1019 x 635..756 of 1024x768).
4. **"Interface in the top right corner" did not move CoP's HUD texture.**
   CS: the hud_states window is the panel (y 647); CoP: the window covers the
   screen and the panel (back) is at y 635 inside it, so moving the window by
   its own y moved nothing. Now the lift is "window y + back y" (CS: 647, same
   as before; CoP: 635), shared via g_touch_hud_top_ui with TouchHudPlace and
   the ammo zone. CoP's zone icons (rad/fire/acid/psi) are under the minimap,
   not at the HUD: they are now detached from the HUD's move and size and
   drawn with the minimap's size/alpha. The main-menu editor preview gets the
   same lift and converts CoP's relative minimap units (it was ~0.3 px).
   Verified on the tablet: the whole panel moves to the top right; editor
   zones enclose the minimap and HUD. Cross-project: the lift is
   game-independent and gives identical numbers for CS -> safe to cherry-pick,
   **not yet propagated**.
5. **App icon**: CoP's radiation disc from the original xrEngine.exe (largest
   frame there is 64x64; no larger copy exists in the install -- icon.ico is
   a torrent-site logo, the others a CD/soundtrack picture). Legacy
   mipmap-*/ic_launcher.png 48/72/96/144/192 with transparent corners, disc at
   the same share as the CS icon (186/192); colour upscaled after extending the
   rim colour outwards, edge = 8x supersampled circle (smooth). HyperOS puts
   such icons on a white tile, like the CS one (user's choice; an adaptive icon
   with transparent background showed on a black tile and was dropped).
   versionCode 1 -> 3 so launchers refresh the cached icon; the home-screen
   shortcut on the tablet still showed the cached CS icon (launcher cache).

Settings restored after the tests: touch_hud_up 0, load_last_save back to the
player's value. Backup APK: ~/apk_backups/cop-2026-10-06-options-hud-icon.apk.

## 2026-10-06 — multiplayer crash, auto-login, review, performance measurements

### Fixed (verified on the POCO Pad)
1. **Multiplayer button crashed** (`ui_mp_main.script:123: attempt to call global
   'connect_error_cb' (a nil value)`). All seven script delegate types
   (connect_error_cb, login_operation_cb, store_operation_cb,
   account_operation_cb, suggest_nicks_cb, account_profiles_cb, found_email_cb)
   were nil in Lua: mixed_delegate registers itself through a static member of
   a class template, which is only instantiated if used -- nothing used it.
   DEFINE_MIXED_DELEGATE_SCRIPT now references it. Multiplayer menu, LAN login
   work. Game-independent, probably upstream too. CS: not yet propagated.
2. **Logged-out player was logged in again at every start**: the port created
   the local "Stalker" profile unconditionally (CS change of 24.09). Now
   `profile_auto_login` (user.ltx): 0 on logout, 1 on any login. CS: same code,
   not yet propagated.
3. **cfg_save/cfg_load took the extension at the last dot of the whole path**:
   `cfg_save tmp` wrote `/storage/emulated/0/Android/data/app.stalker.ltx`
   (Permission denied) -- the options dialog saves `tmp` before applying and
   loads it on Cancel. Upstream bug (any dotted folder: Android packages,
   ~/.local). Now only the file name is looked at; a failed write is reported.
4. **dp8: one std::mt19937 shared by all threads** (data race; UBSan in
   dp8_fuzz). thread_local; dp8_test + 3 fuzz runs clean under ASan/UBSan.
5. **Clear Sky 1.5.10 compatibility active in CoP**: a 12-byte server setup
   switched the client into the 1.5.10 packet layout; a client sending the CS
   1.5.10 build hash skipped the server's file check. Both now ClearSkyMode
   only (no change for CS).
6. Minor: bounded strcpy of the Linux account name; repeated identical console
   commands (CoP surge script: snd_volume_music 0 every update) logged once.

### Review scope (honest)
Reviewed: network input (dp8 + tests, client setup handling, server
connect/auth, file transfer limits), Android registry file, script export
registration, cfg file commands, port-added code scanned for unbounded C
string/memory calls. Not reviewed line by line: the ~77k added lines as a
whole (renderer, touch UI); the CS server protections were read, not re-tested
(no second client available).

### Performance (tablet, Zaton start, renderer_vk_r2a, 2560x1600, standing)
- Frame 28.6 ms (35 FPS). GPU 28.4 ms -> GPU-bound; CPU render thread ~20 ms.
- GPU per pass (23 frames): G-buffer (position+albedo, 844 draws, 230k
  polygons) 15.5-15.8 ms; sky2 + clouds + combine_1 (one pass) 9.2 ms; final
  pass (AA, HUD, fonts) 2.7 ms; bloom + water 0.9 ms. SSAO setting: no effect
  on r2a (9.17 vs 9.14 ms).
- CPU (cpu_sample, main thread 70% of samples): LuaJIT GC ~10%
  (lj_alloc_free, gc_sweep, gc_traverse_tab, luabind object_rep dtor);
  CLevel::script_gc parallel task 5-44 ms (spikes); CALifeUpdateManager::update
  12-21 ms parallel task; particles ~7% (incl. a random engine constructed per
  call); scheduler 1.8 ms/frame steady.
- Hitches: Vulkan pipelines built on first sight 12-39 ms (19 in ~5 min of
  play); one 88 ms render hitch with no texture/pipeline work (cause unknown).
- SoC 73 C, thermal headroom 0.63.

### Proposed (not implemented yet; for both CoP and CS, renderer/engine code)
Lossless (allowed in all renderers):
1. G-buffer: sort opaque draws front to back inside each shader group so the
   Adreno low-resolution Z rejects hidden pixels early (image unchanged).
2. Combined sky/sun pass: draw sky/clouds only where depth is at the far plane
   (depth test instead of full-screen overdraw); check combine_1 cost alone.
3. Pipeline hitches: record pipeline keys seen in play, build them during
   the next loading screen (cache hits are cheap); later: build unseen ones on
   a worker thread.
4. Lua GC: smaller incremental steps every frame instead of big script_gc
   bursts (removes the 44 ms spikes, same total work).
5. Particles: reuse one random generator per thread.
Bigger, needs the user's explicit yes (CS rule): G-buffer packing
(reconstruct position from depth -- less bandwidth in the 15.5 ms pass).
Quality cuts / frame generation: lite renderer only.

## 2026-10-06 — FPS work: results of the six approved items
Tablet, Zaton start, renderer_vk_r2a, 2560x1600, time frozen. Baseline 28.2-28.6
ms frame, GPU 28.1-28.5, G-buffer 15.3, sky+clouds+combine_1 9.0-9.1 ms. Noise
±0.5 ms when cool; after ~20 min of benches the SoC sits at 68-73 C and the
same scene reads 32-36 ms, so every A/B was interleaved in one session.
Diagnostics (vk_exp): scissor 1x1 -> GPU 5.2 ms (fragment-bound); without
alpha-tested passes 18.8 ms, without trees 18.9 -- foliage is ~7 ms.

1. **Near first (r2_front_to_back)** — 2827b3d52, default 0: no gain. Same
   commit fixes `cmp_pass` (`>=` was not a strict weak ordering: undefined
   behaviour in std::sort).
   Foliage depth pre-pass (the effective form of "skip hidden pixels"):
   04962d960, reverted in 6cb3f8c9f. Picture identical (0.12% pixels differ, same
   as frozen-time noise) but slower: G-buffer 15.3 -> 17.6 ms with discard in
   the main pass (FS invocations 12.8M -> 19.5M: no early rejection with
   discard on Adreno); +0.4 ms with the EQUAL variant without discard
   (12.8M -> 17.6M). The cost is rasterising and texturing the leaf cards,
   which a pre-pass doubles. Stock `r2_zfill` (shadow shaders): 33.7 vs 35.2 ms
   mean of 3 hot pairs (inside the noise), +1 ms CPU, and dark speckles
   around branches (its depth does not match the main pass) -- not usable.
2. **Sky only where no geometry** — not lossless: combine_1 blends the scene
   over the sky by fog, so the sky is needed under geometry too. The existing
   vk_sky_skip already limits combine_1 to geometry pixels by stencil. Sky alone
   is ~0.6 ms.
3. **Shader warm list** — not needed: the on-disk VkPipelineCache already
   works (one build over 2 ms in a cold session).
4. **Lua GC spread over frames** — not achievable: LuaJIT's atomic phase is
   indivisible; time-sliced steps were still 16-103 ms. Reverted.
5. **"Particle RNG"** — the per-call generator was in TaskManager::TryToSteal
   (5d28e5ac4): plain modulo of fast_lc16, picking itself counts as an attempt,
   early return with fewer than two workers. CPU-side; frame time unchanged
   (GPU-bound).
6. **G-buffer packing** — position RGBA16F split into two RG16F targets,
   bit-identical (e2dae8ab8, reverted in f90dd06de): 28.0 vs 28.5 ms, G-buffer
   15.27 vs 15.3 -- no gain. Earlier quick tests (4-byte position: 23.7 ms)
   were misleading: the shaders wrote incomplete data, depth read 0 or garbage,
   combine_1 treated pixels as sky, and an unwritten extra target compressed to
   nothing. The real cost is the bytes written, ~1 ms per 4 B/px. A lossless
   9 B/px layout (normal 12+12 bit octahedral + hemi in RGBA8, material in R8,
   depth from the depth buffer) would save roughly 1 ms, and needs sampling the
   depth buffer while combine_1 keeps it attached for the stencil test
   (read-only depth attachment in the Vulkan backend). Not done; for the user.

User settings restored after the benches (load_last_save byte for byte,
renderer_vk_r2a, r2_ssao st_opt_high, r__detail_density 0.6,
profile_auto_login 1, touch_hud_up 0). Experiment shaders removed from the
tablet's data folder.

## 2026-10-06 — audit fixes (commits 08a7ed605, b02af29ff; luabind 9fbe53b)
Report: AUDIT_COP_2026-10-06.md. Implemented: H1 vk_wait_fence (8 s limit) + vk_fatal on DEVICE_LOST/failed submit;
H2 quit flushes the background save and screenshot (android_add_flush_hook / android_flush_pending); M1 GC throttle follows
the Lua state; M2 atomic cfg_save that skips unchanged content; M3 render reset only after HIDDEN/MINIMIZED (shade: none);
M4 luabind VM epoch (lua_reference / weak_ref); M5 configChanges (+locale, fontScale, ...) and process killed in onDestroy;
M6 sync never deletes after a partial scan, deletions go to .trash (14 days); M7 audio focus (Kotlin, polled every 0.5 s) and
check_device (ALC_CONNECTED -> alcReopenDeviceSOFT); M8 video crop bounds; L1 wait-idle; L2 live console only in debuggable
builds or with a live_console file (XR_LIVE_CONSOLE); L4 controller close; L5 touch release on deactivate; L6 -nosplash;
L7 thread detach in static destructors; xr_terminate reports the exception and aborts (exit() ran static destructors under the
system audio thread). Not done: L3 (wrap layer lossy names, missing lstat/fstatat wraps), L8-L10, manifest Vulkan hint.
Tested on the POCO Pad: save+quit x4 (save loads afterwards), shade (no reset), home (reset + sound resume), font scale 1.3
(no activity recreation), two reloads, FPS unchanged (28.1 ms). Not tested: DEVICE_LOST path (no way to inject), Bluetooth
route change, incoming call, MediaCodec crop, low-memory.
Observation: the first three save+quit attempts of an earlier build ended in xr_terminate right after "save"; four later runs
(new build with the terminate diagnostics) never did. Not reproduced; the new terminate log line will name the exception if it
returns.

## 2026-10-07 — touch/HUD/options batch (commits 48a0982ec, 1c5a83f6f, aabb20fd1)
Done and checked on the POCO Pad: sleep (the Android "any key / tap ends the sequence" rule in CUISequencer now applies only to
grab_input sequences; tutorial_sleep sets g_touch_sleep_tutorial -> use button becomes Sleep with a generated bed icon, the tip is
tappable, sleep dialog works, time advances); quick-slot key frames hidden on touch (HUD frames, inventory labels, and the frames baked
into ui_inGame2_inventory_back covered by a patch of the same texture); touch_hide_quickbar setting (+ checkbox in Controls);
Talk button for non-hostile squad members; no Use/Inspect for dead mutants; knife and bolt fire repeat with no interval (verified: bolt
presses every ~4 frames); aim assist at monsters only when their enemy is the actor; Game tab rewritten into the scroll list
(Text/Voice language incl. text-only languages, Autosave 5 min after Autosave, FPS/Mods last), Language + Interface style + window mode
hidden, Updates button works (opens Telegram); touch editor fits the CoP window; first-run defaults (renderer_vk_r1, preset Default,
fullscreen borderless; the latter forced and hidden in CoP only); PDA task circle scaled with the enlarged spot (map_spot.cpp).
Not reproduced / open: save preview showing the menu (new builds give correct previews in 7 attempts; saves "рендер/ной/спать" made
earlier show the save dialog -- the scene is now held for 6 frames while the capture is pending, unverified as the cause);
medkit quantity rectangle moving up (could not find any special case in code or XML; needs a screenshot).
Clear Sky (android-port 2f0fa696c): shared parts only -- defaults, PDA circle, knife/bolt fire. CoP-only: talk, mutant inspect, sleep,
quick bar, aim assist, options layout.

## 2026-10-20: перенос правок Тени Чернобыля
Из soc-support перенесены общие правки 11-20.10 (тег-бэкап `backup/20261020-pre-soc-sync`): путь кэша конвейеров Vulkan и
защита скриптовых run_talk_dialog/money/relations, кэш программ для констант шейдеров, сброс устройства при смене
r__supersample и отчёт о видеочипе, вершины SCALED во float (Adreno 750), вторая строка списка разрешений, perf_report,
видимый курсор касания, помощь в прицеливании сквозь редкий куст, чтение сохранения через read() и путь с русскими
именами, очередь событий SDL, контролёр без анимаций пси-атаки, Init(x, y, w, h) скриптов, рамка окна ниже 768 строк,
опция «Показывать компьютерный курсор при нажатии» (строка в Мобильном управлении), меню без падения при отсутствующей
странице. Не перенесено (только ТЧ): сжатие окон 4:3, задания с подцелями (подсказки меток, двойной тап, провал+выполнение),
иконки предупреждений ТЧ, «all» при новой игре, временные бета-ключи dce0c7c6a. Сборка поставлена на S26 и планшет,
меню на планшете открывается.

## 2026-10-20 (вечер): второй перенос правок Тени Чернобыля
Из soc-support перенесены общие правки ТЧ-патчей `_p`..`_y` (тег-бэкап `backup/20261020-pre-soc-sync2`):
- диагностика вылетов: стек прошлого вылета и хвост оборванного журнала, события системы (`android_diag.txt`: снимок экрана,
  onTrimMemory, клавиши громкости, FLAG_SECURE), причина выхода от Android (ApplicationExitInfo, строки tombstone),
  чёрный ящик `blackbox.bin`, память раз в 2 с; Kotlin-часть перенесена в `MainActivity` ЗП и разрешение DETECT_SCREEN_CAPTURE;
- Vulkan: качество текстур без сброса мипов, сборка `depth_downs` (SSAO) на Mali, ленивая загрузка текстур на чипах без BC
  (`vk_lazy_textures`), точечная выборка нефильтруемых float-форматов (пересвет на Mali), `vk_depth_clip`;
- полоса ввода прячется вместе с клавиатурой (ImeOverlay, line_edit_control);
- «Карусель», «Невесомость», «Пух» не падают на живом без физики персонажа (вороны); бюрер без `anti_aim_effectors`
  и с костью `bip01_head` не падает; переход-телепорт мода со `story_id == ID` не ломает загрузку;
- стационарный пулемёт: NaN в углах ствола не принимается (вылет `_valid(bi.mTransform)`);
- помощь в прицеливании без рывков (гистерезис, плавная доля ошибки), `aim_assist_debug 2`;
- подписи редактора кнопок без ножниц списка и в главном меню;
- оружие с циклической анимацией выстрела выходит из стрельбы в покой;
- `level.vertex_in_direction` / `level.vertex_position` / `object:vertex_in_direction` / `location_on_path` с вершиной u32(-1)
  не читают за массив (на arm64 это SIGSEGV; скрипты ЗП тоже их вызывают).
Не перенесено (только ТЧ или под `ShadowOfChernobylMode`): адаптация «Повелителя Зоны» ТЧ (`mobile_adapt.script`, кнопка в
меню паузы), кружок игрока в КПК, ширина ленты сообщений ТЧ, защита костюмов долей хита, задания торговцев ТЧ,
радиус радиации ТЧ, текст про папку ТЧ в окне модов. Правки под `ShadowOfChernobylMode` в перенесённых коммитах в ЗП не действуют.
Clear Sky собирается из soc-support -- правки движка у неё уже были; Kotlin-диагностика перенесена в её `MainActivity` (901176075).


**Полные APK Чистого неба и Зова Припяти (20.10):** данные игры вшиты в APK, при первом запуске распаковываются тем же
экраном, что у ТЧ (`LauncherActivity` + `PackInstaller`, шрифт и полоса загрузки ЗП в `assets/loading`); APK без
`assets/pack` (обычная сборка для разработки) сразу запускает игру, как раньше. `pack_full_apk.py` теперь берёт файлы из
всех подпапок (у ЧН/ЗП архивы в `levels/`, `resources/`, `localization/<язык>/`, `mp/`, `patches/`).
Решение пользователя: из озвучек в APK только русская и английская -- остальные языки (по ~50-290 МБ каждый) не кладутся,
иначе ЧН не помещается в предел обычного ZIP (4 ГБ; ZIP64 ни apksigner, ни установщик Android не принимают). Движок
находит языки по папкам `localization/` сам, поэтому в списке выбора языка остаются только `rus` и `eng`.


## xrMPE на мобильном порту (с 19.11.2026)

Задача пользователя: перенести мод «X-Ray Multiplayer Extension» (xrMPE 0.9, кооператив и Defence для ЗП) на порт, чтобы телефоны играли с ПК. Сервер создаётся на смартфоне, лаунчер повторяет ПК-лаунчер, мод ставится одним ZIP.

Решения и результаты (подробности: `docs/xrmpe/RECON.md`, `docs/xrmpe/NET_PROTOCOL.md`):
- **Этап 1 (разведка)**: мод = форк OpenXRay 1.6.02 (x86), исходников нет; аддон `.addon` = tar с тремя db; большая часть кооператива в Lua/конфигах, C++-часть (game_sv/cl_Cooperative/Defence, лобби, отряды, GNS) воспроизводится по бинарникам.
- **Этап 2 (аддоны)**: `.dscript` дописывается к `.script` в `CScriptEngine::do_file` (так делает xrMPE); `CLocatorAPI::android_mount_xrmpe` подключает `xrmpe/{patches,mp,addons}/*.db` из папки игрока, когда задан `-xrmpe` или файл `xrmpe_on`. Режим -- `g_xrmpe_mode`. Аддон-tar распаковывает установщик ZIP (этап 7), движок tar не читает.
- **Этап 3 (сеть)**: `src/xrNetServer/dplay8/gns.{h,cpp}` -- GameNetworkingSockets 1.4.1 (OpenSSL, protobuf) за теми же интерфейсами, что dp8 (`dp8::server_iface`/`client_iface`); выбирается при `g_xrmpe_mode`. Зависимости собираются в `E:\xrmpe_deps` (`XR_GNS_ROOT`); без них сборка идёт как раньше.
- Перенос ограничен ЗП (`android-cop`); ТЧ/ЧН не затронуты.
- **Этап 3 проверен на живом сервере**: GNS-клиент (`gns.cpp`, x86_64 в WSL) прошёл рукопожатие и получил описание игры и пакеты от ПК-сервера xrMPE 0.9; раскладка описания (737 байт) снята с пакета (`xrmpe_desc.h`).
- **Этап 4 (начат, 19.11.2026)**: типы игры `eGameIDDefence` (бит 5), `eGameIDOpenWorld` (бит 6), `eGameIDCooperative` (бит 7) вместо нереализованных DominationZone; строки разбора `cooperative/coop`, `defence/df`; CLSID `SV_COOP/CL_COOP/SV_DF/CL_DF` и регистрация в фабрике; скелеты `game_sv/cl_Cooperative` и `Defence` поверх Deathmatch; `xrmpe_script.cpp` -- первая партия Lua-функций мода (`OnServer`, `GameType`, `IsDedicatedServer`, `IsServerClient`, `IsActorNetReady`, `LocalActor`, `u_EventSend*`, ...). Недостающие Lua-функции: `docs/xrmpe/LUA_API_DELTA.md`. Правил режимов (A-Life в кооперативе, волны Defence, лобби, отряды) ещё нет.
- **Этап 4, проверка на планшете (19.11.2026, Poco Pad M1, патч-APK `xrmpe1`)**: данные xrMPE (патчи, карты, аддон, ~4,5 ГБ) лежат в `/sdcard/STALKER Call of Pripyat/xrmpe/{patches,mp,addons}`, режим включается файлом `xrmpe_on` в `Android/data/app.stalker.callofpripyat/files/`; запуск сервера -- живая консоль (`android_cmd.txt`): `start server(zaton/cooperative/hname=probe/maxplayers=4/public=0/minplayers=1/difficulty=gd_stalker/portsv=5446) client(localhost)`.
  - Работает: подключение архивов мода (`xrMPE: режим включён`), загрузка скриптов мода (после экспорта `CActorMP`, `cse_actor_mp`, `cse_alife_item_guitar`, `cse_alife_bloodsucker`), экран загрузки, старт загрузки уровня (`Loading objects`).
  - Правки по ходу: `UILoadingScreen::Update` без шкалы не падает; `g_tfString2HitType` принимает `chemical` и не падает на неизвестных (`flash` -> wound); `CWeaponRPG7::Load` берёт ракету из `ammo_class`, если нет `rocket_class`.
  - Блокирует: Lua-классы клиента из `class_registrator.script` мода, которых нет в движке (`CInventoryItemObject`, `CActivatedItem`, `CProjector`, `CDeactivatorDetector`, `CGuitar`, `CWeaponStatMgun`); после загрузки скриптов падение `Can't find variable box_size in [zat_b12_documents_2]` (предмет-документ ошибочно читается как патроны -- вероятно из-за незарегистрированного класса предмета).
  - Скрипты мониторинга: `E:\xrmpe_probe\iter.ps1` (сборка, установка, запуск, журнал), журнал игры -- `/sdcard/STALKER Call of Pripyat/logs/openxray_poco pad m1.log`.
- **Этап 4/5, результат на планшете (19.11.2026)**: сервер `cooperative` на Poco Pad M1 грузит уровень `zaton`, спавнит 1867 объектов и игрока, локальный клиент подключается через GNS, идёт кадр мира (~40 FPS), открывается окно выбора униформы (режим пока на базе Deathmatch). Внешний GNS-клиент (`gns_probe`, WSL) подключился к серверу планшета по Wi-Fi (192.168.101.6:5446) и получил описание игры `coop/zaton/1.0`, 737 байт.
  - Правки в этой серии: экспорт клиентских Lua-классов `CInventoryItemObject/CGuitar/CActivatedItem/CDeactivatorDetector/CProjector`; коллиматорные прицелы без `scope_texture`; `crouch_coef`/`sprint_koef` из `walk_crouch_coef`/`sprint_coef`; `Process_spawn` не сверяет тип игры у кооператива (`-use_all_spawn`); проверка команд `game_cl_Deathmatch` не применяется к coop/defence.
  - Ещё нет: имя аддона в описании (`xrmpe_callofpripyat.addon` без параметра `-addon`), игровые правила кооператива, A-Life, лобби, отряды, проверка с ПК-клиентом.
- **Правила кооператива, начало (19.11.2026)**: `game_sv_Cooperative` (поверх Deathmatch): секции `cooperative_base_cost`/`coop_team`, скины «модель:профиль» очищаются от профиля, без лимитов/раундов/аномалий, фаза сразу INPROGRESS, при подключении игрок сразу спавнится актёром (первый -- Дегтярёв, остальные -- напарники). Секция `[actor_animation]` в конфигах мода отсутствует -- углы стрейфа по умолчанию. Сборка прошла; на планшете не проверено: Wi-Fi-отладка отключилась (порт mdns 192.168.101.6 отказывает), APK `xrmpe1` собран, но не установлен.
- **Правила кооператива, проверка (19.11.2026)**: `game_cl_Cooperative` без меню униформы/покупок (`CanCallSkinMenu/CanCallBuyMenu` = false, скин назначает сервер). На планшете игрок сразу появляется в мире (журнал: `respawned as actor`), выдаётся 1000 денег из `coop_team`. Видны проблемы: персонаж стоит в T-позе (анимации скина `stalker_hero_degtyarev_1` не подхватились), на экране остались счётчики DM (0/10, деньги), камера от третьего лица. Скриншот: `E:\xrmpe_probe\xrmpe_tablet_coop_actor.png`.
- **A-Life в кооперативе (19.11.2026, поздний вечер)**: `game_sv_Cooperative` создаёт `CALifeSimulator` (параметры сетевой игры -> `all.spawn`, `new`); герой из spawn-файла (секция `actor`) в A-Life не создаётся, его вершины (`g_coop_start`) становятся точкой появления игроков (`mp_actor`), уровневый граф грузится в `new_game` до спавна; симуляция стоит, пока нет игрока; `CSE_ALifeDynamicObject::on_register` не падает без уровня; отсутствующие группы улучшений пропускаются. Первая партия Lua-функций мода (`get_nearest_actor`, `teleport_*`, заглушки заданий/отрядов). На планшете: мир zaton с живой симуляцией (1365 отрисовок), 28-30 FPS, ошибок Lua нет. Индикаторы DM скрыты, T-поза была героем spawn-файла.

## 20.11 xrMPE: лаунчер по образцу ПК, ZIP мода
- Лаунчер (XrmpeLauncherActivity.kt) выровнен по ПК-лаунчеру xrMPE 0.9.0.0b: боковая панель Главная/Сервер/Аддоны/Настройки, «Поддержать», новости 0.9, на «Сервере» карточка «Зов Припяти Кооп / Начало новой игры», «Опции сервера» сворачиваются, кнопка «Создать сервер». Клиент (подключение по IP) доступен кнопкой на «Главной».
- ZIP мода: E:\phone_transfer\xrMPE_CoP_Coop_0.9.0.0b_mobile.zip (4,7 ГБ, 22 файла, zip64, проверен чтением). Установка через «Аддоны» на устройстве ещё не проверена.
- Не сделано: список сохранений на странице «Сервер», вкладки «Лаунчер/Общее» в настройках, задания/отряды/волны «Защиты», игра с реальным вторым клиентом.

## 20.11 ночь: интерфейс лаунчера как у ПК, режим «Оборона»
- Лаунчер xrMPE переписан заново (XrmpeLauncherActivity.kt): вёрстка в координатах окна ПК-лаунчера 1276x818 с масштабом на экран, шрифты Inter, значки (Fluent/VectorDrawable), фон, картинки спонсоров и логотип -- всё вынуто из xrmpe-launcher.exe (ресурсы Avalonia); тексты -- из ru-RU.axaml. Страницы: Главная (новость 0.9, спонсоры, окно «Подробнее»), Сервер (имя, режим, сложность, игроки, «Начало новой игры», сохранения, «Опции сервера», «Создать сервер»), Аддоны (карточка Зов Припяти Кооп, ОТКЛЮЧИТЬ, установка из ZIP), Настройки (языки, чекбоксы, ПРИМЕНИТЬ/ПО УМОЛЧАНИЮ/ТЕХ. ПОДДЕРЖКА). «Клиент» добавлен сверх ПК (подключение по адресу, на ПК делается из меню игры). Картинки трёх новостей/карточки аддонов взяты скриншотами с ПК-лаунчера (ПК-лаунчер качает их из сети).
- Установка ZIP из командной строки: am start -n app.stalker.callofpripyat/.XrmpeLauncherActivity --es zip /sdcard/Download/x.zip; проверено на 300 МБ.
- «Оборона» без аддона кооператива (как на ПК -- аддоны взаимоисключающие): лаунчер пишет в xrmpe_on «defence» (--es xrmpe_mode defence), LocatorAPI не подключает папку addons/. Причина падения Обороны была в том, что system.ltx аддона CoP (персонажи Затона) перекрывал system.ltx патчей (df_baryer и др.).
- Оборона на Барьере: карта грузится, выбор униформы, спавн игрока работает (скелет на Deathmatch). Трупы сталкеров (df_br_xrmpe_corpse_*) пропускаются сервером (нужен ИИ-граф); волны мутантов, раунды, задания и отряды -- не сделано.
- Диагностика в CSE_ALifeTraderAbstract::specific_character (Msg по списку персонажей при пустом наборе) -- можно оставить, срабатывает только перед фатальной ошибкой.
- Значок и название приложения лаунчера: «xrMPE Launcher», значок -- логотип xrMPE (res/drawable-nodpi/xr_logo.png).
- Не сделано (20.11 ночь): волны мутантов «Обороны» (нужен ИИ-граф уровня на клиентах и серверная логика из xrGame.dll мода), сохранения кооператива (консольная `save` работает только в одиночной игре, загрузка заново создаёт mp_actor игроков), задания/отряды/лобби, ПК-клиент xrMPE -> планшет (нужно разрешение на запуск игры на ПК), пустая плашка по центру сверху в HUD кооператива.
- Сохранения кооператива (написано, НЕ проверено на устройстве -- беспроводной adb планшета отвалился около 02:40): консольная `save [имя]` разрешена хосту коопа и пишет файл coop_<имя>.scop (game_sv_Cooperative::save_game -> A-Life сервера); сервер с `load=coop_<имя>` в строке запуска грузит A-Life из сохранения, убирает из него игроков (purge_saved_players, запоминает точку первого игрока в g_coop_start) и создаёт игроков заново. Лаунчер: список coop_*.scop на странице «Сервер», выбор, «Создать сервер» добавляет load=, «Удалить» стирает файлы. Проверить первым делом: save -> перезапуск сервера с load= -> игрок появляется на месте, NPC/предметы те же. Если падает -- `-no_coop_alife` не поможет, откатить правки в alife_simulator.cpp (ветка g_coop_load) и purge_saved_players.
- 20.11 утро, сохранения кооператива ПРОВЕРЕНЫ на планшете: `save test1` -> coop_test1.scop (449 КБ); из лаунчера выбрана запись -> `load=coop_test1` -> «из сохранения убрано игроков: 1», игра в мире, FATAL/Lua-ошибок нет. Починено: в консольной save для коопа не вызывать Actor() (ассерт GameID()==single). Не проверено: что NPC/предметы после загрузки совпадают с моментом сохранения (глазами не сверял), кнопка «Удалить» и сохранение из HUD-кнопки диска.
- Худ мода: панель отряда (hud_squad из ui_game_xrmpe.xml мода: текстуры ui_ingame_hud_squad_*, красная полоска здоровья, имя над ней, значки «ранен/мёртв») добавлена в CUIGameDM (UIGameDM.cpp: InitHudSquad/UpdateHudSquad), показывается в кооперативе и «Обороне» для других игроков (до 3), слева под значком рюкзака (справа на телефоне кнопки). Здоровье берётся из CEntityAlive игрока. Проверено на планшете: панель рисуется; с файлом `$fs_root$/xrmpe_hud_self` показывает и себя (для проверки без второго игрока). Не проверено с реальным вторым игроком, значки ранен/мёртв, мелковат шрифт имени.

## 20.11 день: ПК-клиент xrMPE подключается к серверу на планшете
- Причины, по которым ПК-клиент не заходил (найдены по логу ПК `E:\X-Ray Multiplayer Extension\game\_appdata_\logs\xray_nxvvsx.log`, дампу сервера `net_sv_dump 1` и дизассемблированию xrNetServer.dll/xrGame.dll мода):
  1. xrMPE использует свои сигнатуры системных сообщений: 0x15092018/0x18012020 вместо 0x12071980/0x26111975 (NET_Messages.h: `net_sys_sign1/2()` по `g_xrmpe_mode`; настройка-подтверждение 8 байт, пинг 20 байт). Без этого клиент ждал подтверждения 60 с.
  2. `game_sv_GameState::CheckNewPlayer`: ПК-клиент сообщает «онлайн-аккаунт» -> отказ `mp_use_offline_mode`; в режиме xrMPE аккаунт принудительно оффлайн (player_account::force_offline), затем `CheckPlayerName`.
  3. `GameEventQueue::Release` падал по R_ASSERT(!ready.empty()) при отключении клиента во время обработки его события -- теперь молча выходит.
  4. Состояние игры (M_SV_CONFIG_GAME): у xrMPE после трёх байтов (голосование, контроль попаданий, сбор статистики) идёт ещё один байт (game_cl_GameState+0xab); сервер и клиент в режиме xrMPE пишут/читают его.
  5. Всё ещё блокирует: клиент получает все 1495 объектов A-Life Затона (в коопе все «онлайн») и создаёт их дольше ~100 с, затем таймаут «Wait client request connection data time out: reconnecting» до M_SV_CONFIG_FINISHED (сервер его шлёт). Начата фильтрация для удалённого клиента по радиусу 120 м вокруг игроков (xrServer_CL_connect.cpp, conn_ref_positions) -- ещё не проверена, нужна дозагрузка объектов при приближении.
- Рабочие скрипты: E:\xrmpe_probe\pcctl.ps1 (ввод команд в консоль ПК-игры, проверяет, что окно игры на переднем плане; `-noopen` если консоль уже открыта), lch_play.ps1 (кнопка «ИГРАТЬ» лаунчера через UI Automation), sv.ps1 (APK+сервер на планшете), dmp.py/rva.py/xref.py (разбор дампа/дизассемблирование). Консоль ПК: ввод только с английской раскладкой, клавиши с задержкой ~220 мс (иначе буква-перестановки).
- Сервер выдаёт сырые пакеты по `net_sv_dump 1` (живая консоль android_cmd.txt).
- Осталось: проверить фильтр по радиусу и дозагрузку, снимки худа, killfeed/Tab/чат, волны Обороны, задания/отряды.
- 20.11 вечер: ПК-клиент ВОШЁЛ в игру на сервере планшета (Затон, кооператив). На планшете панель отряда показывает «Stalker» и «PCplayer». Снимки: E:\xrmpe_probe\pc_n1.png (ПК), tab_n1.png (планшет).
  Решающая находка: клиент мода (синхронизация клиента, xrGame.dll+0x35fac0) ждёт от сервера подтверждения запроса данных -- сообщения типа 24 (M_CLIENT_REQUEST_CONNECTION_DATA, тот же id, что клиент шлёт сам); оно ставит флаг +0x48744, без него ждёт ~100 с и отключается. Сервер шлёт его в OnCL_Connected удалённому клиенту (xrServer_CL_connect.cpp). Фильтр по радиусу (120 м, conn_ref_positions) оставлен: удалённому клиенту сразу уходят только близкие объекты (15 из 1495); дозагрузка дальних объектов по приближению ещё не сделана.
  Адрес планшета 192.168.101.6:39473 (порт меняется). Следующее: худ ПК vs планшет, killfeed/Tab/чат, значки ранен/мёртв, дозагрузка объектов, проверка в обратную сторону (видит ли ПК планшетного игрока и NPC).
- 20.11 вечер 2 (после входа ПК в игру): 
  * Краш сервера на планшете через ~5 мин: бесконечная рекурсия в xrServer::Process_event_destroy (дочерний предмет не удалялся из children из-за Android-охранника «не владелец» -> переполнение стека). Исправлено: собственный клиент сервера может удалять серверные объекты (A-Life), ребёнок, оставшийся в списке, убирается.
  * Краш ПК-клиента на загрузке (xr_logic.script:1515 из xr_conditions.counter_greater, actor nil): bind_anomaly_zone.script берёт get_story_object("actor") в net_spawn, а у клиента актёр появляется только после M_CLIENTREADY. Решение: аномальные зоны (CSE_ALifeCustomZone) не шлются при подключении, а приходят при дозагрузке.
  * Дозагрузка объектов удалённому клиенту (xrServer::StreamObjectsToRemote/SendSpawnStream, раз в секунду, радиус 150 м, до 25 объектов за раз, список отправленного в xrClientData::m_stream_sent). Лог «ПК-клиенту ... дослано объектов». Также лог каждого объекта, уходящего ПК при подключении («сервер -> ПК: спавн»).
  * APK собран (E:\phone_transfer\STALKER CoP Patch OBT xrmpe1.apk, 20:14) -- НЕ проверен: адб планшета отвалился в 20:05 (Wi-Fi-отладка выключилась, mdns видит только S26), нужен свежий порт.
true

### 21.11 (ночь): ПК-клиент в игре, сервер планшета стабилен

- Проверено на APK xrmpe1 от 20:14: ПК (PCplayer) заходит на сервер планшета, оба видны в панели отряда на планшете; на ПК худ (миникарта, шкалы, быстрые слоты). Сервер живёт, дослано-объектов и падения в Process_event_destroy не воспроизвелись.
- ПК-клиент падает на `xr_logic.script: attempt to index local 'obj'` -- pstor_store/pstor_retrieve вызываются с nil (db.actor на чистом клиенте не задаётся). Лечение для проверки: на ПК положен переопределяющий файл `E:\X-Ray Multiplayer Extension\game\gamedata\scripts\xr_logic.script` (копия из мода + `if obj == nil then return ... end` в pstor_store/pstor_retrieve). Корень (кто и зачем вызывает с nil) НЕ найден; Lua-стек не доступен. Уберёте файл -- ПК снова падает.
- Расхождение: на ПК ночь и тёмный лес, на планшете день -- время/погода клиенту не синхронизируются.
- Ловушка: после переустановки APK меняется uid; файлы старого владельца в /sdcard/Android/data/app.../files нельзя писать, а созданные shell -- тоже (читать можно). Лечение: каталоги levels/localization/mp/patches/resources скопированы shell-ом (читаются), gamedata и корневые файлы пересозданы приложением; остатки переименованы в *.old/*.sh/_appdata_.a348. xrmpe_start.txt должен быть chmod 666 (sv.ps1 делает).
- Сервер после отключения ПК перестаёт принимать новое подключение (ПК: "Timed out"); перед каждой попыткой перезапускать сервер (sv.ps1).
- Скрипты: E:\xrmpe_probe\shotwin.ps1 -out файл (скриншот только окна игры, без других мониторов).

### 21.11 (ночь, продолжение): время/погода, обратное направление

- Игровое время сервера идёт ровно (~9:00..10:00, x10), но яркость на ПК скачет (54 -> 8 -> 3): ПК живёт на своей погоде/времени. Сервер погоду клиентам не слал.
- Из дизассемблирования xrGame.dll ПК: level.set_weather на сервере шлёт M_GAMEMESSAGE, затем u16 0x38, stringZ имя погоды, u8 принудительно. Добавлено `xrmpe_send_weather` (xrServer_CL_connect.cpp): при set_weather, при подключении и раз в 20 с. Погода на сервере -- цикл "[default]", лог "погода [default] ... отправлена клиентам" есть, но ПК остаётся тёмным (яркость 3) -- причина темноты не только в погоде.
- Гипотеза: в M_UPDATE игровое время читается ПК со смещением (формат состояния игрока xrMPE отличается), поэтому время клиента случайное. Проверка: дамп входящих пакетов клиента (`net_sv_dump 1` теперь пишет и принятые клиентом пакеты, "клиент получил тип ...") при подключении планшета к серверу ПК.
- ПК как сервер: `start server(zaton/cooperative/hname=pctest/maxplayers=4/public=0/minplayers=1/difficulty=gd_stalker/portsv=5446) client(localhost)` в консоли ПК. Показывает лобби коопа (выбор персонажа, 4 слота, «ГОТОВ», чат по [,], лента «присоединился»). Скриншот эталона: E:\xrmpe_probe\pc_n16.png. Брандмауэр Windows спрашивает доступ для xrEngine.exe -- разрешить может только пользователь; пока не разрешено, планшет к серверу ПК не подключается ("Failed to start client").
- Падение ПК-клиента (xr_logic nil) обходится файлом gamedata\scripts\xr_logic.script на ПК; корень не найден.

### 21.11 (ночь 3): планшет как клиент сервера ПК-мода

- Адрес для сервера ПК: `start client(192.168.101.10/name=Tablet/port=5446)` (ip:port в одной строке планшетный клиент не разбирает -- нужен `/port=`). Брандмауэр для xrMPE-exe разрешён пользователем.
- Протокол входа, снятый дампом настоящего клиента ПК (секретные сообщения): M_CREATE_PLAYER_STATE (0x31), M_CL_AUTH (0x1f): u64 хеш файлов + u32 1 + u8 0 + stringZ имя аддона + u8 0; M_SV_DIGEST (0x2c): 32 hex-символа. Хеш xrMPE 0.9.0.0b = 2553469041 (захардкожен первым кандидатом, если сервер прислал имя аддона: g_xrmpe_server_addon).
- Результат: сервер ПК принял планшет (`client : connection accepted`), планшет получил M_SPAWN. Дальше вылет планшета: Lua `smart_terrain.script:841 already_spawned[id] nil`, затем нативный вылет CEntityAlive::reload при net_Spawn сталкера -- данные спавна от сервера ПК читаются со сдвигом (формат STATE ПК-мода отличается в части объектов; не найдено где).
- Диагностика, оставленная в коде: `net_sv_dump 1` теперь пишет и принятые клиентом пакеты (первые 110 байт), расшифрованные защищённые сообщения на сервере и отправляемые клиентом.
- Время/погода: погоду на ПК теперь шлёт сервер (0x38), но ПК остаётся тёмным; причина, вероятно, в чтении времени из M_UPDATE. Сверить с настоящим M_UPDATE от сервера ПК не удалось: планшет вылетает на спавне раньше.

### 21.11 (день): тёмный ПК, игрок на ПК
- Список погод/циклов (default_clear/cloudy/rain/thunder, [default] как 24 окружения) пишется в лог при подключении ПК-клиента.
- Тесты яркости ПК: сдвиг времени окружения (xrmpe_env_shift) и смена погоды на ПК не дают системного эффекта; принудительная погода (forced=1) после именованных циклов делает ПК чёрным (ночь), [default] разово принудительно + далее не принудительно -- ПК остаётся тусклым. Причина не найдена: ПК не следует времени из M_UPDATE (формат времени совпадает с настоящим сервером ПК: u64 игра, float, u64 окружение, float).
- На сервере ПК (лобби -> Enter -> игра) в 9:32 погода так же пасмурная/тусклая: часть тёмного вида -- родная погода ПК-мода.
- ПК-игрок на планшете виден живым (стоит, рюкзак, граната); у ПК в HUD иконка радиации и пустые слоты; предметы ему сервер шлёт (спавн 6913..6917 с родителем 6912), ПК их не показывает -- формат спавна предметов/актёра для ПК не сверен.
- Планшет клиентом к серверу ПК: "Data verification failed" с хешем 2553469041 (раньше принимало) -- причина не найдена; world-спавны на клиенте при addon пропускаются (только mp_*), чтобы не падать.
- g_xrmpe_ps_variant по умолчанию 2; дампы спавна актёров/предметов к ПК пишутся в лог.

### 21.11 (вечер): причина тёмного ПК найдена
- У ПК-мода номера событий GE_* от 26 сдвинуты: его GE_GAME_EVENT = 36, у нас 34 (0..25 совпадают). Наш сервер отбрасывал его событие 36 ("Защита сервера: событие 36 отброшено") -- то самое "клиент готов / уровень zaton", после чего ПК оставался в ночном/тёмном состоянии.
- Сделан перевод номеров (net_xrmpe_remap_packet в Level_network_messages.cpp): сервер -- вход от удалённого клиента (-2 для >=36) и SendTo_LL (+2 для >=34); клиент -- CLevel::Send и приём M_EVENT/M_EVENT_PACK, если есть g_xrmpe_server_addon. Где именно в 26..33 два лишних события -- не сверено.
- Итог: ПК-клиент на сервере планшета светлый и стабильный (яркость 72 вместо 8). Осталось: у ПК нет оружия в слоте/предметов, иконка радиации; планшет как клиент сервера ПК: хеш принимается только пока ПК-сервер в лобби; ПК-сервер падает "Game Event not implemented" на событии планшета 34 (теперь шлётся как 36 -- проверить).
- Логи: события от удалённых клиентов ("xrMPE событие от"), отправка клиента ("xrMPE клиент шлёт"), дамп спавна актёров/предметов к ПК.
true
cat > /tmp/note.txt <<'EOF'

### 21.11 (вечер 2): движение, мобильный HUD, ПК-сервер
- Движение ПК -> планшет работает: M_CL_UPDATE от ПК (объект = его актёр, 49 байт) принимается и применяется, планшет видит игрока ПК идущим (живой, с рюкзаком); на минимапе ПК виден зелёный маркер игрока планшета. Добавлен лог "xrMPE: M_CL_UPDATE от ..." (xrServer.cpp).
- Мобильный интерфейс мода уже работает: колесо (кнопка АК с круговыми стрелками) показывает нижний ряд: команда-чат, чат, список игроков (удержание), голосование, безопасный режим, колесо действий, мировой маркер, голосовой чат, информация о сети. Список игроков (удержание) показывает PCplayer/Stalker с фрагами/смертями; чат шлёт сообщение (в логе "Stalker : hello"), лента сверху слева показывает системные строки. На ПК чат от планшета не появился -- формат/номер сообщения мода не сверен.
- Явное GE_OWNERSHIP_TAKE ПК-клиенту (после спавна предметов) проверено и убрано: x0 в быстрых слотах и пустой слот оружия не изменились. Предметы хозяина (6913..6917) идут ПК через broadcast, а не как владельцу (CL=локальный клиент). x0 -- возможно просто отсутствие расходников у ПК-игрока (аптечки/бинта сервер не выдаёт).
- Планшет клиентом ПК-сервера: сервер ПК шлёт игровые сообщения с другими номерами -- клиент падал в TranslateGameMessage (R_ASSERT "Unknown Game Message"); теперь на Android пишет "Неизвестное игровое сообщение N" и пропускает. Дамп принятых клиентом пакетов включается сам при g_xrmpe_server_addon. Второе подключение к ПК-серверу после первого даёт "Data verification failed" (-2, тишина) -- ПК-сервер нужно перезапускать перед каждой попыткой (лобби -> подключение за ~60 с).
EOF
MSYS_NO_PATHCONV=1 wsl -e bash -c 'cat /mnt/c/Users/NXVVSX/AppData/Local/Temp/note.txt >/dev/null 2>&1; true'; cp /tmp/note.txt /e/xrmpe_probe/note_tmp.txt; MSYS_NO_PATHCONV=1 wsl -e bash -c 'cat /mnt/e/xrmpe_probe/note_tmp.txt >> ~/xray-cop/PROGRESS_COP.md && tail -3 ~/xray-cop/PROGRESS_COP.md | cut -c1-120'

### 21.11 (вечер 2): движение, мобильный HUD, ПК-сервер
- Движение ПК -> планшет работает: M_CL_UPDATE от ПК (объект = его актёр, 49 байт) принимается и применяется, планшет видит игрока ПК идущим (живой, с рюкзаком); на минимапе ПК виден зелёный маркер игрока планшета. Добавлен лог "xrMPE: M_CL_UPDATE от ..." (xrServer.cpp).
- Мобильный интерфейс мода уже работает: колесо (кнопка АК с круговыми стрелками) показывает нижний ряд: чат команде, чат, список игроков (удержание), голосование, безопасный режим, колесо действий, мировой маркер, голосовой чат, информация о сети. Список игроков (удержание) показывает PCplayer/Stalker с фрагами и смертями; чат шлёт сообщение (в логе "Stalker : hello"), лента сверху слева показывает системные строки. На ПК чат от планшета не появился -- формат или номер сообщения мода не сверен.
- Явное GE_OWNERSHIP_TAKE ПК-клиенту после спавна предметов проверено и убрано: x0 в быстрых слотах и пустой слот оружия не изменились. Предметы хозяина (6913..6917) идут ПК через broadcast, а не как владельцу (CL = локальный клиент). x0 возможно просто отсутствие расходников у ПК-игрока.
- Планшет клиентом ПК-сервера: сервер ПК шлёт игровые сообщения с другими номерами, клиент падал в TranslateGameMessage (R_ASSERT "Unknown Game Message"); теперь на Android пишет "Неизвестное игровое сообщение N" и пропускает. Дамп принятых клиентом пакетов включается сам при g_xrmpe_server_addon. Повторное подключение к ПК-серверу после первого даёт "Data verification failed" (-2, тишина): ПК-сервер перезапускать перед каждой попыткой.

### 21.11 (вечер 3): худ мода на мобайле как на ПК
- Разметка мода (maingame.xml, zone_map.xml из xrmpe_configs.db) задана в пикселях экрана 1080p с привязкой к краям (anchor="bot-right" и др.), масштаб = высота экрана / 1080. В движке добавлен режим `CUIXml::m_pixel_layout` (xrUICore): `InitWindow` и `InitProgressBar` считают положение и размер по дереву узлов (прямоугольник родителя из его атрибутов) и переводят пиксели в виртуальные 1024x768. Включается только при `g_xrmpe_mode` в сетевой игре (UIMainIngameWnd, UIZoneMap); в остальных режимах разметка прежняя.
- UIMainIngameWnd: читает maingame.xml без суффикса _16, быстрые слоты `quick_slot_%d` (значок предмета в дочернем узле icon, счётчик x0 красным как на ПК, слоты по умолчанию mp_medkit/energy_drink/mp_antirad/conserva из user.ltx), без сенсорного преобразования худа (TouchLayout/DrawHudStates пропущены), кольцо шума скрыто.
- UIHudStatesWnd: узлы мода вложены в `back` -- локальный корень переносится на него, дети крепятся к m_back; значок оружия вписывается в прямоугольник `static_wpn_icon` с сохранением пропорций. Полосы здоровья/выносливости -- по узлам мода.
- UIZoneMap: мини-карта слева внизу, компас мода (полоса ui_ingame_compass_bar_rus/eng сдвигается по курсу, 2 пикселя на градус, число градусов), привязка окон к углу экрана.
- Проверено на планшете (скриншот сверен с ПК): полосы, окно оружия, 4 быстрых слота с x0, мини-карта с компасом "ЮВ 161 Ю". Не сделано: радиационный значок и индикаторы (нужен тест с радиацией), строка отряда осталась слева (справа кнопки), узлы indik_* нет в разметке мода.
- Экран планшета: при заблокированном экране игра вылетала в CHUDManager::OnUIReset (pUIGame == null при сбросе устройства) -- добавлена проверка. sv.ps1 теперь будит экран (KEYCODE_WAKEUP). Поставить в тест: `wm dismiss-keyguard`.

### 21.11 (вечер 4): чат планшет -> ПК
- Чат ПК-мода: команда одним байтом (s8) и без метки команды в конце; у нас s16 и метка -- ПК показывал "яStalker: ...". Сервер (xrServer::SendTo_LL) переписывает M_CHAT_MESSAGE удалённым клиентам xrMPE в формат мода, клиент в xrMPE-режиме (Level_network_messages.cpp, M_CHAT_MESSAGE при OnClient) приводит входящий чат к нашему формату. Проверено: сообщение с планшета на ПК -- "Stalker: fixed_chat" без мусора; чат ПК -> планшет шёл и раньше ("PCplayer : hi"). Серверный чат (консольная команда chat) ПК показывает.
- Тест чата с планшета: открыть колесо (кнопка АК с кругами), нажать кнопку чата (320,1453 при 2560x1600), `input text`, Enter. Если колесо уже открыто, первое нажатие его закрывает -- проверять скриншотом.
- Худ ПК: слоты x0 -- норма (расходников у игрока нет); пустой слот оружия у ПК-игрока -- нож не выбран/не в слоте у ПК, не решено.

### 21-22.11 (ночь): оружие ПК, "мёртвый" планшет
- Реальный сервер ПК выдаёт игроку АК-74 (30/180 патронов) и 2 банки тушёнки, оружие сразу в руках; наш сервер -- нож, фонарь, бинокль, патроны 9x18. Консоль `xrmpe_loadout 1` (game_sv_cooperative.cpp) добавляет мод-АК и 5 пачек 5.45: на планшете АК в руках, но у ПК-клиента при этом "ИГРА ОКОНЧЕНА: один из персонажей погиб" (с тушёнкой) или вылет в NET_Packet::r_u16 (без неё, BugTrap) -- формат спавна АК/патронов для ПК не совпал. По умолчанию выключено (0).
- Базовый запуск (без выдачи) ПК живой, "игры окончена" нет; мёртвым игрока телефона вижу только при лежащей позе на экране ПК (камера вниз-вперёд, скрипт pcmouse.ps1 -dx/-dy поворачивает мышь ПК).
- Варианты состояния игрока 3/4 (время смерти 0 / 0xFFFFFFFF) добавлены (`xrmpe_ps_variant 3|4`), на "ИГРА ОКОНЧЕНА" не повлияли (тест шёл вместе с выдачей АК).
- Планшет как клиент ПК-сервера: принимается только на свежем запуске приложения и не всегда; после входа спавны мира пропускаются, дамп mp_* пакетов (NET_Client.cpp, при g_xrmpe_server_addon) для сверки формата АК пока не снят. Скрипты: trial.ps1/trial2.ps1 (сервер планшета + ПК-клиент), pcsrv_cycle.ps1 (ПК-сервер + планшет), pcmouse.ps1.
- Лог обновления ПК-клиента: xrServer.cpp пишет "M_CL_UPDATE от PCplayer" с hex (каждый 60-й), "обновление актёра" со здоровьем.

### 22.11 (день): краши/«Игра окончена» на ПК-клиенте -- причина найдена
- Планшет снова на Wi-Fi adb (пара по коду; порт меняется, скрипты в E:\xrmpe_probe используют 192.168.101.6:41447 -- обновлять через sed).
- ПК-клиент на сервере планшета падал (BugTrap, стек NET_Packet::r_u16 <- xrGame.dll+3c805b) или показывал «ИГРА ОКОНЧЕНА -- один из персонажей погиб», случайно между запусками, независимо от оружия. Разбор минидампа (E:\xrmpe_probe\mdmp.py + objdump xrGame.dll): цепочка game_cl TranslateGameMessage (сообщение 8, игрок подключился) -> создание состояния игрока -> game_PlayerState::net_Import (2b23b0) -> чтение аккаунта (3c7ef0: u32, stringZ, stringZ, u8, u8, u16 число наград, пары u16). ПК-мод читает состояние игрока с запасом за концом пакета (нужные поля после аккаунта не выяснены), потому читает чужие байты/конец.
- Починка: серверу при отправке ПК-клиенту сообщения игры №8 дописывает 32 нулевых байта (xrServer.cpp, SendTo_LL). После этого ПК-клиент не падает и «Игра окончена» не показывает (прогон trial2.ps1 -lo 2). Также флаг «мёртв» у наблюдателя до спавна скрыт при отправке (game_base.cpp net_Export: VERY_VERY_DEAD снимается, если SPECTATOR) -- флаг 0x0e давал «персонаж погиб».
- Раскладка состояния игрока по дизассемблеру мода: u16 флаги-полнота, u8 команда, 4×s16, s32 деньги, u8 ранг, u16 флаги, u16 пинг, u16 id, s8 скин, u8 голос, u16 ?, u32 время смерти, u8 ?, [аккаунт]. Наша раскладка совпадает по длине, но деньги/ранг сдвинуты на байт (af_count лишний) -- не исправлено.
- Новые консольные команды: xrmpe_ev <событие> <получатель> [hex] (GE_GAME_EVENT без актёра, для лобби ПК), xrmpe_wpn_pad N (нули в конце состояния оружия), xrmpe_loadout 2 (пистолет mp_wpn_pm вместо АК). Логи: игровые сообщения и все не-обновления пакеты на ПК-клиента (первые 80/400).
- Планшет клиентом ПК-сервера: в лобби ПК планшет виден игроком «Stalker» (не готов), игра не стартует, пока он не «готов»; сообщение готовности мода не найдено (GAME_EVENT_PLAYER_READY=0 через xrmpe_ev 0 0 не проверено -- вход планшета в лобби нестабилен). Если ПК жмёт Enter раньше входа планшета -- планшет остаётся зрителем без спавна.
- Открыто: оружие в слоте/руках ПК-игрока (окно оружия пустое, ПК шлёт wpn_state 00 00 00 08 ff по кругу для первого предмета), «планшет мёртв на ПК» (после починки не проверялось отдельно), нож.

### 22.11 (вечер): итог перед передачей
- Главная находка: номер игрового сообщения у ПК-мода u16 (у нас u32) -- исправлено в обе стороны (SendTo_LL и приём M_GAMEMESSAGE на клиенте). Раскладка состояния игрока переписана под мод (u16 признак, без af_count, +u16 перед временем, +u8 после) -- собрана, на устройстве не проверена. «Игра окончена» оставалась детерминированной до этой правки (deaths=-6144 у мода).
- Промпт передачи: Desktop\STALKER Clear Sky Mobile\NEXT_SESSION_XRMPE.md.
