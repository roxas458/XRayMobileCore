# XRayMobileCore

**Modernizing OpenXRay Mobile for Android — architecture, performance and energy efficiency.**

XRayMobileCore is a source-level modernization project inspired by [ModernCore](https://github.com/xKumorio/ModernCore). It aims to replace legacy engine bottlenecks with modern mobile-oriented implementations while preserving original gameplay, visual fidelity and mod compatibility. It is not a new engine from scratch, nor merely a collection of configuration tweaks.

## Project goals

- Separate simulation and rendering where correctness permits; introduce dependency-aware parallel jobs.
- Optimize ARM64 hot paths using measured NEON/SIMD improvements and portable fallbacks.
- Modernize rendering: evaluate Vulkan, GPU-driven culling, Hi-Z, batching, instancing and indirect draws against the existing backend.
- Reduce CPU/GPU synchronization, draw submission overhead and unnecessary state changes.
- Introduce asynchronous resource streaming, bounded caches and efficient memory allocation.
- Optimize physics, animation, A-Life and NPC processing without changing gameplay semantics.
- Improve sustained FPS, frame pacing, memory usage, battery consumption and thermal behavior on Adreno and Mali.
- Preserve original assets, saves and mod compatibility wherever feasible; document unavoidable differences.

## Engineering principles

1. Audit and profile before rewriting. Do not assume the existing engine is single-threaded or that Vulkan is automatically faster.
2. Keep gameplay timing independent of render FPS where possible; preserve simulation correctness.
3. Preserve a working baseline and fallback paths during subsystem migrations.
4. Avoid data races, unsafe GPU resource lifetimes, unbounded queues and hot-path allocations.
5. Never claim performance gains without reproducible device measurements. ModernCore's reported FPS is inspiration, not an XRayMobileCore performance guarantee.
6. Compare identical scenes, settings, resolution and game data. Record device, SoC, GPU, OS, driver, thermal state and build revision.
7. Respect upstream licenses and attribution; do not redistribute proprietary game assets without authorization.
8. Work in the existing main branch; keep changes reviewable and document tests and unresolved limitations.

## 0.1.0 — Engine Audit & Performance Profiling

Status: in progress. Partial source-level profiling and instrumentation exist in the Android Call of Pripyat tree. Their integration, build and on-device behavior have not been validated on current Android hardware. Equivalent `MobilePerformanceProfiler` integration is not confirmed in Clear Sky or Shadow of Chernobyl. No performance gains are claimed.

- [ ] Inventory source tree, build system, dependencies, licenses and supported Android ABIs.
- [ ] Trace engine startup, main loop, simulation, rendering, resource loading and Android/JNI lifecycle.
- [ ] Identify actual rendering backend and graphics capabilities.
- [ ] Audit thread ownership, synchronization, CPU hot paths and GPU bottlenecks.
- [ ] Audit RAM, graphics memory estimates, allocations and resource lifetimes.
- [ ] Identify ARM64/NEON candidates and portable fallbacks.
- [ ] Implement opt-in profiling with bounded overhead: FPS, frame times, CPU subsystem timings, draw calls, memory and supported GPU timestamps.
- [ ] Export reproducible benchmark data; mark unavailable counters explicitly.
- [ ] Establish baseline on real Android hardware, test profiler overhead and add regression tests.
- [ ] Publish findings and prioritize architectural replacements based on evidence.

## Provisional roadmap

| Version | Milestone |
| --- | --- |
| 0.1.0 | Engine audit and performance profiling |
| 0.2.0 | ARM64 and NEON optimization |
| 0.3.0 | Multithreaded engine architecture |
| 0.4.0 | Mobile rendering overhaul |
| 0.5.0 | GPU-driven rendering |
| 0.6.0 | Memory and asynchronous resource streaming |
| 0.7.0 | Physics and A-Life optimization |
| 0.8.0 | Thermal and power efficiency |
| 0.9.0 | Compatibility and stabilization |
| 1.0.0 | Validated stable release |

Milestones are proposals, not implemented features. Their order may change after profiling.

## Validation

Measure median and tail frame times (p95/p99), sustained FPS, CPU/GPU time, peak memory, loading times, thermal throttling and energy consumption where reliable instrumentation is available. Compare against the unmodified mobile port. Test representative outdoor and indoor scenes, combat, NPC-heavy areas, save/load, level transitions and Android suspend/resume. Build and runtime compatibility must be verified before release.

## Цель проекта

XRayMobileCore — фундаментальная модернизация существующего OpenXRay Mobile по аналогии с ModernCore, непосредственно на уровне исходников. Приоритеты: многопоточность, ARM64/NEON, современный мобильный рендеринг, GPU-driven rendering, стриминг ресурсов, оптимизация памяти, физики и A-Life, стабильный frametime и энергоэффективность. Не снижать качество графики ради показателей FPS. Все результаты подтверждать реальными измерениями. Разработка ведётся в ветке main. Первый этап — аудит и встроенный профилировщик, затем архитектурная переработка на основании измерений.


## Manual Android ARM64 builds

Android packaging is split into independent, manually triggered workflows. Both compile the shared native engine, but each packages and validates only its own game application:

- [Clear Sky ARM64 debug APK](.github/workflows/android-arm64-clear-sky.yml)
- [Shadow of Chernobyl ARM64 debug APK](.github/workflows/android-arm64-shadow-of-chernobyl.yml)

The current Shadow of Chernobyl workflow intentionally builds from `mobile/CS_Clear_Sky`: the maintained SoC Android module (`android/app-soc`) and its `res/fsgame_soc.ltx` packaging configuration live in that shared engine tree. The separate `mobile/SoC_Shadow_of_Chernobyl` directory is an older source snapshot and is not the input used by that workflow.

These workflows run only on `workflow_dispatch`; pushes and pull requests do not start Android builds automatically.
