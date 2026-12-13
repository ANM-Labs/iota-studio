# Iota Studio — Android Port & Mobile Architecture

This document summarizes the Android port of **Iota Studio** on branch `feat/android-support`, including the native/GLES 3.00 architecture, ARM Mali-G68 shader findings, mobile performance controls, responsive phone/tablet UX, and the build/testing workflow.

---

## 1. Architecture Overview

The Android app reuses the shared C++20 core, model, audio DSP, and rendering engine without duplicating scene logic:

- **Shared C++ Engine & RHI**:
  - `iota::engine::SceneRenderer` (`libs/engine/src/scene_renderer.cpp`) renders compositions, effects, particles, and 3D `ParticleForm` fields.
  - `iota::rhi::WebGl2RenderDevice` (`libs/rhi_webgl2/src/webgl2_device.cpp`) drives OpenGL ES 3.00 on Android via EGL / `GLSurfaceView`.
- **JNI Bridge (`apps/android/app/src/main/cpp/iota_jni.cpp`)**:
  - Owns `AndroidEngineState` (`project`, `audio`, `device`, `renderer`, `commandStack`, performance settings, and a 30-entry `errorLog` ring buffer).
  - Bridges `MediaCodec` audio decoding, SAF `.iota` open/save (`nativeSaveProjectToPath`), asset import (`nativeImportLocalAsset`), layer/effect CRUD, and `CommandStack` undo/redo (60-step capacity).
- **Jetpack Compose UI (`apps/android/app/src/main/kotlin/dev/vorlie/iotastudio/`)**:
  - `MainActivity.kt` — Dark-studio root layout (`#0B0D12` / `#38D4FF`), viewport, transport bar, and navigation to sub-screens.
  - `WindowLayout.kt` — Responsive `StudioLayoutClass` (`CompactPhone`, `LandscapePhone`, `Tablet`).
  - `ProjectsScreen.kt` — Full-screen project hub (Active Project card, **Save As `.iota`**, **Open `.iota`**, **New**, bundled templates, and `RecentProjectsStore`).
  - `InspectorPanel.kt` — 2-tab touch editor (**Layers** + **Properties**) with `ScrubNumberBar`, collapsible groups, `mvarf` audio-reactive bindings, and undo/redo.
  - `AudioLibraryScreen.kt` — `MediaStore` + SAF audio picker with `"Synth Test"` quick reset.
  - `SettingsScreen.kt` — Performance controls, Diagnostics, expandable **Engine & Shader Log**, and About & Credits.

---

## 2. GLES 3.00 & ARM Mali-G68 Shader Findings

Desktop Iota shaders target `#version 450 core`, whereas Android uses OpenGL ES 3.00 (`#version 300 es`). Testing on **Samsung Galaxy M34 5G (ARM Mali-G68 MP4, Valhall)** vs **x86_64 Tablet AVD (`emulator-5554`)** surfaced several mobile-specific issues and fixes:

### A. GLSL 450 → GLSL ES 3.00 Adapter (`adaptGlslToEs300`)
Implemented in `libs/rhi_webgl2/src/webgl2_device.cpp`:
- Prepends `#version 300 es` with explicit `precision highp float;`, `precision highp int;`, and `precision highp sampler2D;`.
- Neutralizes `precision mediump float;` and `precision lowp float;` overrides so noise and hash functions are not truncated to FP16 on Mali.
- Strips desktop `layout(binding = N)` qualifiers (illegal in GLSL ES 3.00) while preserving `layout(location = N)`.
- Upgrades legacy `texture2D(` calls to `texture(`.

### B. Mali Valhall Grid-Seam Artifact in Procedural Noise
**Symptom:** `Beyond SDR` (`AudioNebula.glsl`) rendered cleanly on x86_64, but showed sharp horizontal, vertical, and 37°-rotated grid seams spaced at 1.0-unit intervals on ARM Mali-G68.

**Root Causes:**
1. `hash21(vec2 p)` mutated its `in` parameter `p` (`p = fract(...); p += ...;`) and was invoked 4× inline inside nested `mix(mix(...))` calls in `valueNoise(vec2 p)`. On Mali Valhall, this triggered `in`-parameter aliasing / FMA reassociation discontinuities along integer cell boundaries (`floor(p)`).
2. `assets/templates/beyond_sdr.iota` embeds its own `AudioNebula.glsl`, `shader_1.glsl`, and `WaterDroplets.glsl`, so fixes must be applied both to `libs/engine/src/builtin_shader_library.cpp` and to the template archive.

**Verified Fix Pattern:**
```glsl
float hash21(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

float valueNoise(vec2 p) {
  vec2 i = floor(p);
  vec2 f = clamp(p - i, 0.0, 1.0);
  vec2 u = f * f * (3.0 - 2.0 * f);
  float a = hash21(i + vec2(0.0, 0.0));
  float b = hash21(i + vec2(1.0, 0.0));
  float c = hash21(i + vec2(0.0, 1.0));
  float d = hash21(i + vec2(1.0, 1.0));
  return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
```

### C. Reversed `smoothstep` Edges (GLSL ES Undefined Behavior)
In GLSL ES 3.00, `smoothstep(edge0, edge1, x)` is undefined when `edge0 >= edge1`. Desktop drivers often tolerate reversed arguments, but mobile drivers do not.
- Always write `1.0 - smoothstep(lo, hi, x)` (with `lo < hi`, guarding `max(lo + 1e-4, hi)` when computed dynamically).
- Fixed across `AudioNebula.glsl`, `shader_1.glsl`, `WaterDroplets.glsl` (both in `beyond_sdr.iota` and `builtin_shader_library.cpp`), and `kShaderBlackHole`.

### D. Persistent GLES 3.0 Program Binary Cache
- `WebGl2RenderDevice::setShaderCacheDirectory()` (`libs/rhi_webgl2/include/iota/rhi/webgl2_device.hpp`, `webgl2_device.cpp`) caches compiled programs to `cache/shader_cache/` using a 64-bit FNV-1a key over the adapted vertex/fragment GLSL + binary format (`glGetProgramBinary` / `glProgramBinary`, guarded `#ifndef __EMSCRIPTEN__`).
- Wired in `MainActivity.kt` before `nativeInit()`. Eliminates cold-start shader compilation hitches on subsequent launches (25 `.bin` files cached on M34).

### E. Android System Font Fallback
- `FontAtlas::initStbFonts()` (`libs/engine/src/font_atlas.cpp`) now falls back to `/system/fonts/` (`Roboto-Regular.ttf`, `RobotoStatic-Regular.ttf`, `RobotoFlex-Regular.ttf`, `NotoSans-Regular.ttf`, `DroidSans.ttf`, etc.) under `#ifdef __ANDROID__` so `Text` layers render crisply without bundled desktop font paths.

---

## 3. Mobile Performance Controls

Heavy 3D raymarchers (`Black Hole`) and multi-pass templates can saturate mid-range mobile GPUs. The Android build exposes mobile-tuned defaults in `AndroidEngineState` (`iota_jni.cpp`) and `SettingsScreen.kt`:
- **Render Resolution Cap**: `maxRenderEdge` (`720p` / `1080p` / `Native`, plus `480p` quick toggle on the top bar).
- **360° Cubemap Throttling**: `cubemapUpdateInterval = 6` frames and `cubemapMaxFaceSize = 256` during live preview (`SceneRenderer`).
- **Precomp Resolution Scale**: `precompScale = 0.75f` for nested pre-compositions in preview.
- **Fast SDR Mode**: Optional `RGBA8` working render targets instead of `RGBA16F` (`forceSdrTargets`).
- **FXAA**: Disabled by default on high-PPI mobile screens (`fxaaEnabled = false`).
- **FPS Pacing**: `targetFps` (`30`, `60`, or uncapped `0`) to limit thermal throttling.

---

## 4. Responsive Phone & Tablet UX

- **`StudioLayoutClass` (`WindowLayout.kt`)**:
  - `CompactPhone`: Bottom-sheet Inspector, single-column template cards.
  - `LandscapePhone`: Split-pane layout with side Inspector.
  - `Tablet` (`>= 840dp` wide and `>= 480dp` tall, e.g., `2560×1600`): Viewport-first layout with a `360dp` docked right-hand Inspector rail (closed by default, 1 tap via `Inspect`), 2-column template grid, and `720.dp` max-width centered full-screen pages (`Projects`, `Audio Library`, `Settings`).
- **Touch Controls (`InspectorPanel.kt`)**:
  - Fat-finger-proof `ScrubNumberBar` (horizontal drag scrubbing + `-` / `+` fine step buttons).
  - Full property support: `group` (collapsible), `float`, `vec2`, `color` (preset swatches + expandable RGBA sliders), `select` chips, `bool`, `text`, `asset` (SAF import), and `mvarf` (audio source + modulation amount).

---

## 5. Build & Testing Workflow

### Prerequisites
- Android SDK packages: `platform-tools`, `platforms;android-35`, `build-tools;35.0.0`, `ndk;27.2.12479018`.
- Gradle builds dual-ABI native libraries (`arm64-v8a` for phones, `x86_64` for KVM desktop emulators) configured in `apps/android/app/build.gradle.kts`.

### Building & Installing
```bash
cd apps/android
./gradlew assembleDebug --console=plain
```

> **Important `adb` note:** When both a wireless-ADB phone and an AVD emulator are connected, `adb -e` fails with `adb: more than one emulator` (because `_adb-tls-connect._tcp` is treated as an emulator-like transport). Always target a specific device with `adb -s <serial>`:

```bash
adb devices -l
adb -s <serial> install -r apps/android/app/build/outputs/apk/debug/app-debug.apk
```

A PyQt6 helper launcher is also available at `apps/android/android_dev_tool.py` for managing the `medium_tablet` AVD (`--headless` or windowed) and deploying builds.

---

## 6. Offline Video Export (`MediaCodec` + `MediaMuxer`)

Native hardware-accelerated offline MP4 exporting is implemented in `AndroidVideoExporter.kt` and `ExportScreen.kt`:

- **Zero-Copy EGL Surface Pipeline**:
  - Pre-encodes track stereo PCM (`AudioEngine::extractStereoPcm16` via `nativeExtractAudioPcm16`) to AAC (`192 kbps`, `AAC-LC`) in a temporary packet file to avoid audio/video muxer deadlocks.
  - On the `GLSurfaceView` GL thread (`glSurfaceView.queueEvent`), attaches `MediaCodec.createInputSurface()` (`COLOR_FormatSurface`) via `EGL14.eglCreateWindowSurface`, renders each frame deterministically through `nativeRenderExportFrame` (`isExporting = true`, `precompResolutionScale = 1.0f`, full cubemaps, optional FXAA), stamps PTS with `EGLExt.eglPresentationTimeANDROID`, and muxes video + AAC audio with `MediaMuxer`.
- **Export Options & Publishing**:
  - Supports `720p`, `1080p`, `Vertical (1080×1920)`, and `Square (1080×1080)`, `30/60 FPS`, `H.264` / `H.265` (auto-detected via `MediaCodecList`), `8/16/24 Mbps`, `Full / First 10s / Custom` time ranges, live progress/cancel, and `Share MP4`.
  - Saves directly to **Gallery** (`MediaStore.Video.Media` -> `Movies/Iota Studio/`) or any **SAF** location (`Save As…`).
- **Galaxy M34 Benchmark**:
  - `Particle Form` 10s `720p @ 30 FPS` H.264 (16 Mbps) + AAC 192k exported in **3.9s** (~**136 fps**, `19.29 MB`).

---

## 7. Known Limitations & Deferred Work

- **Keyframe Curve Editor**: Projects authored with keyframes on desktop already play back and export accurately via `SceneRenderer`; touch UI keyframe/curve authoring is deferred to a later milestone.
- **MCP Live Bridge**: Out of scope for Android (desktop-only).
