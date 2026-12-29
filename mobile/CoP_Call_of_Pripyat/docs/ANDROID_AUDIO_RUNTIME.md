# Android Audio & Runtime Stabilization (0.1.0, CoP)

## Incident and design

The first ARM64 test APK reached device enumeration before aborting with SIGABRT
in Android AudioTrack/libwilhelm during an OpenAL context creation on a task
worker (Android 14). The platform's exact assertion text was not captured.
A process abort cannot be recovered with a C++ exception or ALC error check.

The pinned OpenAL Soft 1.24.3 supports SDL2 and Oboe backends but no standalone
AAudio backend. Pinned SDL 2.32.10 includes AAudio; CoP targets Android API 28
and above. Reuse SDL2 for output and retain OpenAL for positional audio,
mixing, effects and game sound logic. OpenSL and Oboe are disabled in OpenAL's
Android build; SDL is explicitly restricted to AAudio, never its default
OpenSL/AudioTrack path. OpenAL's null backend remains available.

Initialization runs on the primary SDL thread after Core.Initialize and before
the console loads device settings. A single paused SDL default-stream probe
checks AAudio availability; failure selects OpenAL null before any ALC call.
Null output preserves the OpenAL sound simulation but is silent.
Android enumeration exposes the system default without creating temporary
OpenAL contexts. Hardware opening/context errors after the probe disable
sound through the existing engine no-sound path. No attempt is made to catch
SIGABRT or retry the offending OpenSL backend.

Native launch options: `-audio-null` forces silent OpenAL; `-nosound`
skips OpenAL entirely. For a test with the installed game data, force-stop
before changing modes:

```sh
adb shell am force-stop app.stalker.callofpripyat
adb shell am start -n app.stalker.callofpripyat/.MainActivity --es xray_audio_mode null
# Repeat after force-stop with xray_audio_mode off for no-sound mode.
# Launch normally (no extra) to return to AAudio.
```

Desktop and other mobile game targets retain their
existing backends.

## Verification

Run `bash tests/run_regression.sh` from the CoP directory. The audio policy
test covers success, probe failure, manual null mode, and failure to configure
the OpenAL driver; it does not emulate Android or validate audio playback.

Run the manual GitHub Actions workflow **Android ARM64 - Call of Pripyat**
(NDK r27d, CMake 3.31.10, Gradle 8.11.1). Install the new debug APK with
the same legitimate game data. On Android 14:

- Cold-launch three times. Verify logs include AAudio probe and context-ready
  messages; check that OpenSL does not appear as a playback backend.
- Verify menu audio, music, spatial sound and effects in a loaded level.
- Background/resume, switch audio output (headphones/Bluetooth), and exit.
- Test forced null output and -nosound using the diagnostic intent above.
- Capture `adb logcat` and `xr_events.log` if a failure occurs, including the
  actual Android assertion if present. Validate Vulkan separately.
- Repeat on another supported Android version/device.

Real-device playback, route changes and absence of SIGABRT still require
device testing; successful APK compilation alone does not establish them.

All upstream dependency versions and existing licenses remain unchanged.
