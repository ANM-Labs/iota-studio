# Iota Studio — Qt 6 Migration Follow-Up Investigation

> **Scope & Status:** Research and documentation only. No source files, CMake scripts, dependencies, project formats, ImGui code, or Android code have been modified.
>
> **Location Note:** The repository's existing `docs/` directory is flat and uses uppercase filenames (`docs/ANDROID.md`, `docs/ARCHITECTURE.md`, `docs/CROSS_PLATFORM_AUDIT.md`, `docs/MCP.md`) with no `docs/architecture/` subdirectory. This report lives at `docs/QT_MIGRATION_FOLLOWUP.md` to match existing repository conventions without introducing an arbitrary hierarchy.
>
> **Epistemic Labeling:**
> - **Verified** — directly observed in repository files (with path and line references).
> - **External Fact** — confirmed from current Qt 6 / Qt-Advanced-Docking-System documentation and upstream status.
> - **Assumption** — engineering baseline to be confirmed during Phase 0/1 validation.
> - **Recommendation** — concrete proposed decision.
> - **Unresolved** — decision intentionally gated by a bounded prototype or explicit sign-off.

---

## 1. Executive Summary

This follow-up resolves the three open technical risks identified before beginning the incremental migration to a native Qt 6 Widgets desktop frontend (`apps/studio_qt`) while keeping `libs/` core engines unchanged, Dear ImGui (`apps/studio`) intact for WebAssembly, `apps/android` isolated, and `.iota` compatibility strictly preserved.

| Area | Revised Decision | Key Reason |
|---|---|---|
| **1. Linux System Style & Theme** | **Native system `QStyle` by default (`Follow System`)** — do **not** force `Fusion` universally. Decouple *Widget Style*, *Color Scheme*, and *Editor Surfaces*. | Using `Fusion` with a system palette discards native KDE Breeze geometry, animations, focus rings, and desktop integration. Keep the platform style native wherever it honors color schemes, fall back to `Fusion` + Iota `QPalette` only when an explicit override cannot be honored, and render specialized editor surfaces (Timeline, Graph, SoundKeys, `ScrubSpinBox`) from centralized `EditorSurfaceTokens`. |
| **2. OpenGL Context & Export Independence** | **Never host `Gl45RenderDevice` / `SceneRenderer` inside `QOpenGLWidget`.** Use a persistent offscreen `PreviewRenderHost` feeding thin `ViewportGLWidget` presenter(s), and an independent **export-scoped `ExportRenderRunner`** on a worker thread with its own unshared GL 4.5 context. | `QOpenGLWidget` creates its context lazily and can destroy/recreate it when floated/re-docked; OpenGL VAOs/FBOs/queries are never shared across contexts; and `VideoExportSession` currently borrows the live preview renderer and suspends preview entirely. Only **5 small, surgical changes** are needed — **zero renderer rewrite**. |
| **3. Docking (`QDockWidget` vs. ADS)** | **Native `QDockWidget` initially (Phases 1–2)** behind a thin `WorkspaceDockManager` abstraction, with a **bounded Wayland/Breeze/HiDPI prototype gate** at the end of Phase 1 before deciding whether to adopt Qt-Advanced-Docking-System (ADS) for Phases 3–4. | ADS added native Wayland hybrid drag support and Release 5.0 auto-hide/dark-mode improvements, but still reports occasional Wayland redocking edge-case issues. Starting behind `WorkspaceDockManager` avoids day-one third-party risk while keeping the door open for AE-grade nested floating splits once validated on your target compositors. |
| **4. `libs/editor_core` Granularity** | **Reject a monolithic `EditorSession`.** Extract 8 small, single-responsibility C++20 services incrementally (`DocumentStore`, `SelectionModel`, `ClipboardService`, `EditCommands`, `CommandRegistry`, `PropertySchema`, `TransportController`, `LiveBridgeTarget`). | Prevents recreating the existing `EditorApp` god object under a new name and allows low-risk, commit-sized Phase 0 extraction while `apps/studio` stays green on desktop and WebAssembly. |

---

## 2. Investigation 1 — Linux System Style and Theme Integration

### 2.1 Verified Current State & Why Universal `Fusion` Was Rejected

- **Verified:** The current ImGui frontend applies a single hardcoded dark palette in `apps/studio/src/editor_app.cpp:305-326` (`EditorApp::applyStudioTheme()`), supplemented by inline `ImVec4(...)` colors across panels (e.g., `apps/studio/src/editor_app_inspector.cpp:74-75`, `apps/studio/src/editor_app.cpp:1509`). There is no light mode, no system color-scheme tracking, and no centralized token table.
- **Verified:** Linux system integration currently relies on manual `fork`/`execvp` wrappers around `zenity`/`kdialog` and Fontconfig lookups in `apps/studio/src/platform_desktop.cpp:127-293`, while Windows uses a `PerMonitorV2` DPI manifest in `apps/studio/resources/iota_studio.manifest:1-12`.
- **Why forcing `Fusion` universally is rejected:** The previous report recommended wrapping `Fusion` in `IotaProxyStyle` for all modes. That recommendation equated "Fusion + system palette" with "following the system style." On Linux desktops such as **KDE Plasma** (via `plasma-integration`), forcing `Fusion` throws away the native Breeze `QStyle` — losing native button/scroll/splitter geometry, focus highlights, menu padding, hover animations, and consistent visual rhythm with the rest of the user's desktop.

### 2.2 Three Decoupled Styling Layers

To feel native on Linux while keeping dense creative-editor controls crisp and immune to broken third-party themes, split theming into **three independent layers**:

1. **Widget Style (`QStyle`):** Controls standard chrome (`QMenuBar`, `QToolBar`, `QTreeView`, `QLineEdit`, `QComboBox`, `QScrollBar`, `QSplitter`, dialogs, tooltips).
   - Default to the platform's active `QStyle` (never call `app.setStyle("Fusion")` during `Follow System`).
   - Optionally expose an explicit user preference in Preferences: **Widget Style: `System (Default)` | `Fusion`**.
2. **Color Scheme (`Follow System` | `Iota Dark` | `Iota Light`):** Controls resolved lightness and semantic palette roles.
   - `Follow System` (default) leaves `QApplication::palette()` untouched under native platform integrations so KDE Plasma (`plasma-integration`) updates palettes and widget themes dynamically at runtime.
   - `Iota Dark` / `Iota Light` apply curated Iota `QPalette` + accent tokens.
3. **Specialized Editor Surfaces (`EditorSurfaceTokens`):** Controls custom `QPainter`-drawn creative UI — **Timeline tracks/ruler/markers/playhead/waveforms**, **Graph Editor curves & Bezier handles**, **SoundKeys 3-band spectrum box**, **Viewport letterbox & PerfOverlay HUD**, and **`ScrubSpinBox` numeric scrubbers**.
   - These widgets **never** rely on external `QStyle` internals or brittle QSS rules. They read directly from a centralized immutable C++ `EditorSurfaceTokens` struct resolved from the active color scheme (dark or light), ensuring Iota's distinctive studio craft regardless of desktop style.

### 2.3 Dynamic Theme Resolution Flow

```mermaid
flowchart LR
    ENV["Platform Theme Integration<br/>Linux: plasma-integration / qt6ct / xdg-desktop-portal<br/>Windows: DWM + windows11 style"]
    ENV -->|"Active QStyle +<br/>colorSchemeChanged / ThemeChange /<br/>ApplicationPaletteChange"| TM["ThemeManager"]
    PREF["User Preferences<br/>ColorMode: FollowSystem | IotaDark | IotaLight<br/>WidgetStyle: System | Fusion"] --> TM

    TM -->|"FollowSystem"| SYS["Keep native QStyle & QPalette untouched<br/>Query QStyleHints::colorScheme() (Qt 6.5+)<br/>Fallback: QPalette::Window.lightness() < 128"]
    TM -->|"IotaDark / IotaLight"| OVR["Check if active QStyle honors QPalette override<br/>Yes (Breeze, Fusion, Qt 6.8 windows11): keep style<br/>No (Kvantum, GTK bridges, legacy Vista): fallback to Fusion"]

    SYS --> TOK["EditorSurfaceTokens (Dark or Light)<br/>Centralized C++ struct: surfaces, borders,<br/>accents, timeline, graph, SoundKeys, metrics"]
    OVR --> TOK

    TOK --> ICONS["SvgIconEngine<br/>Re-tints bundled SVGs to active textPrimary/accent"]
    TOK --> CUSTOM["Custom QPainter Editor Surfaces<br/>Timeline · GraphEditor · SoundKeys · ScrubSpinBox · HUD"]
```

### 2.4 Platform Behavior & Fallback Matrix

| Desktop Environment / Configuration | `Follow System` Behavior (**External Fact / Verified Qt 6**) | `Iota Dark` / `Iota Light` Override Behavior (**Recommendation**) | Runtime Theme Switch Handling |
|---|---|---|---|
| **KDE Plasma (Breeze / `plasma-integration`)** | Uses native **Breeze** `QStyle` and KDE's global color scheme dynamically; untouched by Iota. | Keep Breeze `QStyle` and apply curated Iota `QPalette` (Breeze respects `QPalette` cleanly). | Listen to `QStyleHints::colorSchemeChanged`, `QEvent::ThemeChange`, and `QEvent::ApplicationPaletteChange` to re-resolve `EditorSurfaceTokens` and SVG icon tints live. |
| **GNOME / GTK (`xdg-desktop-portal` + Adwaita/QGnomePlatform/GTK style)** | Uses whatever `QStyle` the platform theme configures; portal reports light/dark via `colorScheme()`. | If the active style ignores `QPalette` overrides (common with GTK/pixmap bridges), fall back to `Fusion` + Iota `QPalette` automatically and note it in Preferences. | Same event trio (`colorSchemeChanged` + `ThemeChange` + `ApplicationPaletteChange`). |
| **Hyprland / Sway / i3 with `qt6ct`** | Respects user's `qt6ct` style and palette (note: **External Fact** — `QT_QPA_PLATFORMTHEME=qt6ct` can disconnect dynamic Plasma color-scheme hints; detect via `ApplicationPaletteChange` + `QPalette::Window` luminance fallback!). | Apply Iota `QPalette`; if the configured `qt6ct` style is **Kvantum** (SVG-baked theme that resists palette overrides), fall back to `Fusion` for explicit overrides so `Iota Light`/`Iota Dark` remain legible. | `QEvent::ApplicationPaletteChange` catches live `qt6ct` updates. |
| **Hyprland / Sway / i3 (minimal, no `QPlatformTheme`)** | Qt defaults to `Fusion` (and `colorScheme()` may return `Qt::ColorScheme::Unknown`). | Default `Unknown` safely to **Iota Dark** (neutral studio baseline for HDR previewing), using `Fusion` + Iota `QPalette`. | Falls back cleanly with zero missing-theme warnings. |
| **Windows 10 / 11** | Uses native Qt Windows style (`windows11` on Qt 6.7+/6.8, `windowsvista` fallback). Honors OS light/dark setting. | Use `QStyleHints::setColorScheme()` (Qt 6.8+) + DWM titlebar sync (`DWMWA_USE_IMMUTABLE_DARK_MODE`) with Iota `QPalette`; fall back to `Fusion` on legacy `windowsvista` if dark palette contrast fails. | Reacts to `colorSchemeChanged` without restart. |

### 2.5 Handling Icons & Style-Safety Pitfalls

- **Icon contrast bug (External Fact):** On Linux, forcing a dark palette over a light system icon theme (or vice versa) produces invisible dark-on-dark icons. **Recommendation:** Bundle monochrome vector SVG icons for all Iota editor controls and render them via a tiny custom `QIconEngine` that tints strokes/fills using `EditorSurfaceTokens::textPrimary` / `textMuted` / `accentPrimary` (requiring `Qt6::Svg`). Reserve system theme icons (`QIcon::fromTheme`) only for standard OS file-dialog concepts or fallbacks.
- **Minimal structural QSS only:** Do **not** ship a giant global stylesheet that breaks Breeze metrics or HiDPI padding. Limit QSS strictly to thin layout rules (e.g., dock tab density, splitter handle widths) if needed, and keep specialized surfaces painted directly with `QPainter`.
- **Fallback rule summary:** Check the active style's `objectName()` (case-insensitive) against a tiny explicit compatibility list: styles known to honor `QPalette` (`"breeze"`, `"fusion"`, `"windows11"`) stay active for explicit `Iota Dark`/`Iota Light`; SVG/pixmap-driven styles (`"kvantum"`, `"gtk2"`, `"gtk3"`, `"windowsvista"`) switch to `"Fusion"` **only** during explicit `Iota Dark`/`Iota Light` overrides (never in `Follow System`).

---

## 3. Investigation 2 — OpenGL Context and Export Independence

### 3.1 Verified Current OpenGL Lifecycle

A direct audit of `apps/studio/`, `libs/rhi_gl45/`, `libs/engine/`, `libs/export/`, and `libs/mcp/` establishes the exact current lifecycle:

1. **Single window owns everything (`apps/studio/src/editor_app.cpp`):**
   - `EditorApp::initialize()` (`editor_app.cpp:64-130`) initializes GLFW, requests an **OpenGL 4.5 Core** context (`lines 80-82`), makes it current on the main thread (`line 98`), constructs `Gl45RenderDevice` (`lines 120-125`), and calls `renderer_.initialize(device_.get())` (`line 127`).
   - `EditorApp::shutdown()` (`lines 213-242`) tears down `renderer_.shutdown()`, `device_.reset()`, Dear ImGui, and finally destroys the GLFW window/context (`lines 236-240`).
2. **Symbol loading (`libs/rhi_gl45/src/gl_loader.cpp` & `libs/rhi_gl45/CMakeLists.txt`):**
   - `gl_loader.cpp:19,28` directly includes `<GLFW/glfw3.h>` and calls `glfwGetProcAddress(name)` to load 47+ required GL 4.5 Core functions (`lines 68-117`) plus 7 optional functions (`lines 120-126`).
   - `libs/rhi_gl45/CMakeLists.txt:31` declares `glfw` as a `PRIVATE` link dependency.
   - Windows already includes the `opengl32.dll` fallback for GL 1.1 symbols (`gl_loader.cpp:29-43`).
3. **GPU resource ownership in `Gl45RenderDevice` (`libs/rhi_gl45/src/gl45_device.cpp`):**
   - `initialize()` (`lines 476-615`) creates:
     - **6 VAOs** (`streamVao`, `fsVao`, `overflowVao`, `procVao`, `instVao`, `instOverflowVao`) — **OpenGL container objects that cannot be shared across contexts!**
     - **3 triple-buffered persistent-coherent mapped streaming rings** via `glBufferStorage` + `glMapBufferRange(GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT)` (`lines 491-503, 558-560`), synchronized with `glFenceSync` (`line 393`).
     - **2 `GL_TIME_ELAPSED` timer queries** (`lines 573-579`) — also non-shareable across contexts.
     - Static quad VBO/IBO, lazy double-buffered async readback PBOs (`lines 1631-1643`), and planar video upload PBOs (`lines 647-652`).
     - Enables `GL_TEXTURE_CUBE_MAP_SEAMLESS` (`line 612`).
   - `beginFrame()` (`lines 720-749`) and `endFrame()` (`lines 751-766`) **already** call `impl_->invalidateStateCache()` and `impl_->bindVaoCached(0)`.
   - `shutdown()` (`lines 617-718`) unmaps persistent rings and deletes all sync fences, timer queries, PBOs, FBOs, cubemaps, textures, shaders, VBOs/IBOs, and VAOs (must execute with the owning GL context current).
4. **Hardcoded default framebuffer bindings (`libs/rhi_gl45/src/gl45_device.cpp`):**
   - There are **six** hardcoded `impl_->gl.BindFramebuffer(GL_FRAMEBUFFER, 0)` calls — **not just one** as noted in the initial report:
     - `gl45_device.cpp:1045` (render target creation cleanup)
     - `gl45_device.cpp:1138` (cubemap render target creation cleanup)
     - `gl45_device.cpp:1290` (`bindRenderTarget({}, w, h)`)
     - `gl45_device.cpp:1600` (`readRenderTargetRgba`)
     - `gl45_device.cpp:1654` (`readRenderTargetRgbaAsync`)
     - `gl45_device.cpp:1708` (`readRenderTargetRgbaFloat`)
5. **Renderer resources (`libs/engine/src/scene_renderer.cpp`):**
   - `SceneRenderer::initialize()` (`lines 5611-5650`) allocates **25 built-in shaders** (`lines 1191-1239`), default `texWhite`/`texBlack`, `barHeightsTex`, `spectrumTex`, `dummyCubemap`, and binds `fontCache` (`FontAtlas`) to `device`.
   - `SceneRenderer::renderFrame()` (`line 5832+`) lazily manages per-composition `compTargets`, `compCubemaps`, bloom/blur pyramids, `canvasSnapshotRt`, `maskScratchRt`, `layerFxRt`, `trackMatteRt`, `emitterSampleRt`, temporal blur histories, shader feedback ping-pong targets, custom shader LRU cache, `localTexCache`, and `videoStates` (per-element FFmpeg decoders).
   - **Verified bug found during audit:** `shLyrics` is created at `scene_renderer.cpp:1193` (`shLyrics = device->createShader(...)`), **but omitted from the shader destruction list in `SceneRenderer::shutdown()` (`lines 5752-5762`)**. While `Gl45RenderDevice::shutdown()` frees all alive shader slots at process exit, any standalone `SceneRenderer::shutdown()` / re-init leaks that shader slot until device destruction.
6. **Current export pipeline (`libs/export/src/video_exporter.cpp` & `editor_app.cpp`):**
   - **Verified:** `VideoExportSession` (`video_exporter.cpp:1435-1864`) owns **no** OpenGL context, **no** `IRenderDevice`, and **no** `SceneRenderer`. It simply borrows caller references (`stepFrame(device, renderer, project, audio)`, `lines 1639-1675`), calls `renderer.renderFrame(..., outWidth, outHeight)` (`line 1667`), reads pixels synchronously via `device.readRenderTargetRgba(rt, ...)` (`line 1679`), and writes raw RGBA to FFmpeg's stdin pipe (`lines 1689-1734`).
   - **Verified:** In `EditorApp::tickFrame()` (`editor_app.cpp:436-466`), starting an export **completely suspends live preview rendering** (`if (exportSession_.isActive()) { ... } else { renderFrame(...); }`), mutates the shared `SceneRenderer`'s simulation state (`renderer.resetSimulation()`), and resizes its internal FBOs to export dimensions.
   - **Verified positive precedent:** `HeadlessStudioSession` (`libs/mcp/src/studio_session.cpp:45-104`) already proves that `Gl45RenderDevice` + `SceneRenderer` run reliably inside a standalone hidden offscreen OpenGL 4.5 Core context with zero window UI.

### 3.2 Every Identified Incompatibility & Risk

| # | Issue | Severity | Evidence | Impact Under Qt 6 |
|---|---|---|---|---|
| 1 | `glfwGetProcAddress` + `glfw` link in `iota_rhi_gl45` | **Blocker** | `gl_loader.cpp:19,28`; `libs/rhi_gl45/CMakeLists.txt:31` | Qt-only binaries would be forced to link GLFW just to resolve GL symbols. |
| 2 | 6 hardcoded `BindFramebuffer(GL_FRAMEBUFFER, 0)` calls | **Blocker** (if using `QOpenGLWidget` directly) | `gl45_device.cpp:1045, 1138, 1290, 1600, 1654, 1708` | `QOpenGLWidget` renders into an internal FBO (`defaultFramebufferObject() != 0`); binding `0` writes to the wrong surface or breaks Qt compositing. |
| 3 | Non-shareable GL container objects (VAOs, FBOs, timer queries) | **High** | `gl45_device.cpp:485-579, 658-715` | Even in a shared context group, `Gl45RenderDevice` **must only ever be called from the single context that initialized it**. |
| 4 | `QOpenGLWidget` lazy/volatile context lifecycle | **Critical** | Qt `QOpenGLWidget` contract (**External Fact**) | Context doesn't exist until the widget is shown and can be destroyed/recreated when floating/re-docking/reparenting. Hosting `Gl45RenderDevice` or `SceneRenderer` inside `QOpenGLWidget` breaks hidden rendering, MCP previewing, and active exports! |
| 5 | GL state bleed (`glPixelStorei`, blend, scissor, tex units) | **Medium** | `gl45_device.cpp:796, 831, 859, 879, 924, 1336-1387, 1598, 1651, 1706` | Calling `Gl45RenderDevice` directly on `QOpenGLWidget`'s context risks corrupting Qt's internal painter state if `GL_PACK/UNPACK_ALIGNMENT` or texture bindings aren't restored. |
| 6 | `shLyrics` omitted from `SceneRenderer::shutdown()` | **Low–Med** | `scene_renderer.cpp:1193` vs `5752-5762` | Leaks one shader slot on every renderer re-initialization cycle. |
| 7 | `FontAtlas` worker-thread initialization | **Medium** (for background export) | `font_atlas.cpp:846, 881, 929` | Per-instance `FT_Library`/`FcConfig`/`IDWriteFactory` is mostly isolated, **but** `FcInitLoadConfigAndFonts()` is not guaranteed race-free across threads without a mutex, and Windows DirectWrite needs COM initialization (`CoInitializeEx`) on a worker thread. |
| 8 | Export shares live preview `SceneRenderer` | **Critical** (for export independence) | `editor_app.cpp:436-466`; `video_exporter.cpp:1639-1683` | Violates the core requirement: hiding/docking/destroying the viewport or scrubbing/editing during export would corrupt or abort the export. |

### 3.3 Thread-Safety Audit for Independent Offscreen Export (**Verified**)

| Subsystem | Thread Safety | Evidence |
|---|---|---|
| `Project` & `Project::localAssets` | **Safe via O(1) immutable snapshot** | `SharedBytes` wraps `std::shared_ptr<const std::vector<uint8_t>>` (`libs/model/include/iota/model/scene.hpp:124-185`). Copying `Project` at export start gives the export thread a race-free immutable snapshot with zero asset byte duplication! |
| `AudioEngine` | **Thread-safe** | `extractMonoWindow()`, `extractStereoPcm16()`, `currentFilePath()`, `durationSeconds()`, `hasTrack()` all lock `impl_->trackMutex` (`libs/audio/src/audio_engine.cpp:99, 469-542`). |
| `SceneRenderer` / `Gl45RenderDevice` | **Isolated per-instance** | No mutable global/static GPU state found across `scene_renderer.cpp` or `gl45_device.cpp` (`videoStates`, `particleSystems`, `customShaders`, `mvarEval`, `soundKeysProc`, `liveScriptRuntime` are all instance members inside `Impl`). Note: fix `FontAtlas` init guard (#7 above). |
| `VideoExportSession` | **Already thread-agnostic** | Pure synchronous pipe + `renderFrame` + `readRenderTargetRgba` loop (`video_exporter.cpp:1639-1740`). Only requires its caller's GL context to stay current on that thread. |

### 3.4 Recommended Context & Resource Ownership Model

**Key principle:** Decouple **rendering contexts** from **Qt viewport widgets completely**. `QOpenGLWidget` is reduced to a dumb ~40-line texture presenter!

```mermaid
flowchart TB
    subgraph GUI["GUI Thread (Qt Main Event Loop)"]
        direction TB
        DOC["Project Model<br/>(SharedBytes CoW assets)"]
        PRH["PreviewRenderHost (Application-Owned, Persistent)<br/>• QOffscreenSurface (created on GUI thread)<br/>• QOpenGLContext A (GL 4.5 Core, globalShareContext)<br/>• Owns Gl45RenderDevice + SceneRenderer #1<br/>• Renders offscreen finalOutputTexture() + GLsync fence"]
        VP1["ViewportGLWidget #1 (QOpenGLWidget)<br/>• Owns ONLY 1 quad VAO + 1 blit shader<br/>• Draws shared GLuint texture -> defaultFramebufferObject()<br/>• Safe to hide, resize, float, re-dock, destroy!"]
        VP2["ViewportGLWidget #2 (Optional Precomp / Dual-Monitor)<br/>• Same thin presenter, zero extra SceneRenderer"]
        MCP["MCP LiveBridgeHost<br/>• Renders via PreviewRenderHost even when<br/>  ALL viewports are hidden or closed!"]
    end

    subgraph AUD["Audio Thread (miniaudio)"]
        AE["AudioEngine (trackMutex + atomic clock)"]
    end

    subgraph EXP["Export Worker QThread (Export-Scoped, Independent)"]
        ER["ExportRenderRunner<br/>• QOffscreenSurface (created on GUI thread,<br/>  passed before start — Wayland/EGL safe!)<br/>• QOpenGLContext B (GL 4.5 Core, UNSHARED)<br/>• Owns Gl45RenderDevice #2 + SceneRenderer #2<br/>• Receives O(1) CoW Project snapshot<br/>• Drives VideoExportSession -> FFmpeg pipe"]
    end

    DOC --> PRH
    DOC -. "O(1) CoW snapshot at Begin Export" .-> ER
    AE --> PRH
    AE --> ER
    PRH -->|"Shared GL texture ID + glWaitSync()"| VP1
    PRH -->|"Shared GL texture ID + glWaitSync()"| VP2
    MCP --> PRH
```

**Why this model wins on every constraint:**
1. **Viewport volatility is completely harmless:** Floating, re-docking, hiding, resizing, or closing `ViewportGLWidget` never destroys `Gl45RenderDevice`, `SceneRenderer`, shaders, cubemaps, particle buffers, or video decoders. Multiple viewports (e.g., dual-monitor preview) simply sample the same shared texture (or trigger a second offscreen pass if pinned to different comps).
2. **Export is 100% independent of the viewport AND live editing:** `ExportRenderRunner` owns its own unshared GL 4.5 context, its own `Gl45RenderDevice`, its own `SceneRenderer`, and an immutable CoW `Project` snapshot. You can close the viewport, float panels, switch workspaces, or keep editing the project while a 4K60 export finishes cleanly on the worker thread!
3. **Wayland / EGL safety (**External Fact**):** On Qt 6 Wayland, `QOffscreenSurface::create()` **must** be called on the GUI thread before passing the surface to the worker thread, and worker threads **never** call `swapBuffers()`. Both `PreviewRenderHost` and `ExportRenderRunner` render strictly to FBOs (no worker `swapBuffers()`).
4. **No cross-context container sharing hazards:** Because Context B (Export) is completely **unshared**, there is zero contention, zero fence coupling, and zero chance of a UI driver stall poisoning an export. Only the single immutable color attachment texture of `PreviewRenderHost`'s final offscreen target is shared with `ViewportGLWidget` via `Qt::AA_ShareOpenGLContexts` (synchronized with a lightweight `GLsync` fence).
5. **Memory trade-off note:** A second `Gl45RenderDevice` allocates an additional ~30–40 MB of persistent streaming ring buffers + shader programs only **while an export is actively running**, and frees everything immediately when the export finishes or cancels. On low-VRAM GPUs, a simple toggle (`Low-VRAM Export Mode`) can fall back to main-thread sliced execution on `PreviewRenderHost` — still completely independent of `ViewportGLWidget`.
6. **Zero risk to existing targets:** Existing GLFW `apps/studio`, Emscripten WebGL2, `apps/mcp`, and `apps/android` keep working without a single architectural change.

### 3.5 Smallest Viable Engine Changes (5 Surgical Items — Zero Rewrite)

1. **`libs/rhi_gl45/src/gl_loader.{hpp,cpp}` + `CMakeLists.txt`:** Add `using GlProcResolver = void* (*)(const char*, void* userData);` and an overload `Gl45RenderDevice::initialize(GlProcResolver resolver, void* userData, std::string* outError)`. Keep the existing `initialize(std::string*)` using `glfwGetProcAddress` when `IOTA_RHI_GL45_USE_GLFW` is enabled (default `ON`), so Qt targets simply pass a lambda/trampoline wrapping `QOpenGLContext::getProcAddress` without linking GLFW.
2. **`libs/rhi_gl45/include/iota/rhi/gl45_device.hpp` + `src/gl45_device.cpp`:** Add `void setDefaultFramebuffer(uint32_t fboId) noexcept;` (default `0`) and replace all **6** hardcoded `BindFramebuffer(GL_FRAMEBUFFER, 0)` calls (`lines 1045, 1138, 1290, 1600, 1654, 1708`) with `impl_->defaultFbo`.
3. **`libs/rhi_gl45` (optional helper):** Add `void* createSyncFence()` / `void flush()` (or expose `nativeTextureId` + lightweight fence helper) so `PreviewRenderHost` guarantees rendered pixels are visible before `ViewportGLWidget::paintGL()` samples the shared texture across contexts.
4. **`libs/engine/src/scene_renderer.cpp:5752-5762`:** Add `&impl_->shLyrics` to the shader destruction loop in `SceneRenderer::shutdown()` (fixes the real leak verified in audit).
5. **`libs/engine/src/font_atlas.cpp:881,929`:** Guard `FcInitLoadConfigAndFonts()` with a `static std::mutex` (Linux) and ensure worker-thread COM initialization is safe for `DWriteCreateFactory` (Windows), making concurrent `SceneRenderer` instances 100% thread-safe.

### 3.6 Validation Plan (Must Pass Before Phase 2)

| # | Test Case | Pass Criteria |
|---|---|---|
| 1 | **Float & re-dock `ViewportGLWidget` 20× during playback** (Linux Wayland + X11 + Windows 11) | Zero crashes, zero black frames, zero shader recompilation, `GL_KHR_debug` clean, audio stays continuous. |
| 2 | **Hide/close ALL viewports while playing & trigger MCP `render_preview_frame`** | Audio and `PreviewRenderHost` keep functioning; MCP returns valid non-black PNG at requested dimensions. |
| 3 | **Concurrent export + viewport destroy/recreate + live project edits** | Start a 1080p60 export, immediately close/float/resize viewport and tweak project layers; exported MP4 matches the **snapshot taken at export start** with zero dropped/corrupted frames and zero UI freeze. |
| 4 | **Multiple simultaneous `ViewportGLWidget` instances** (e.g., Main window + floating secondary monitor) | Both display crisp live output with zero extra `SceneRenderer` cost. |
| 5 | **Mixed fractional DPI move** (100% ↔ 150% monitor on Wayland & Windows 11) | Presenter quad scales crisply using `width() * devicePixelRatioF()` with no clipping or blur. |
| 6 | **CI headless smoke test (`QT_QPA_PLATFORM=offscreen` or `xvfb-run` + Mesa `llvmpipe` GL 4.5)** | `iota_studio_qt --smoke-test` initializes `PreviewRenderHost`, renders 5 frames, reads non-black pixels, and shuts down with zero leaks. |

---

## 4. Investigation 3 — Native `QDockWidget` vs. Qt Advanced Docking System (ADS)

### 4.1 Evidence-Based Comparison

| Criterion | Native Qt `QDockWidget` / `QMainWindow` | Qt-Advanced-Docking-System (ADS) |
|---|---|---|
| **Nested dock splits** | Limited: one central widget surrounded by 4 fixed dock areas (`Left`/`Right`/`Top`/`Bottom`); arbitrary nested splits inside areas are constrained. | Full arbitrary binary split-tree everywhere — matches After Effects / Premiere Pro / DaVinci Resolve layouts. |
| **Tabbed panels** | Supported (`tabifyDockWidget`), but no close/float buttons directly inside individual tabs and weaker drag-to-reorder ergonomics. | First-class document & tool tab bars with per-tab close/pin, horizontal overflow scroll, and drag reordering. |
| **Floating dock groups** | **Weak:** Each floated `QDockWidget` becomes its own separate window; floating a *group* of tabbed/split panels together as one secondary window requires manual wrapper `QMainWindow` hacks. | **Native:** Any tab group or nested split tree floats together as a single cohesive secondary window. |
| **Multiple monitors** | Works for individual floated widgets; poor for multi-panel second-monitor workspaces (e.g., floating Project + Inspector + SoundKeys together). | Excellent — entire multi-panel secondary workspaces move and persist cleanly across monitors. |
| **Drag-and-drop & Wayland** | **Reliable everywhere** (delegates entirely to Qt + Wayland compositor). Less polished drop-target indicators. | **External Fact (2025–2026):** Major upstream breakthrough added **native Wayland hybrid drag support** (in-window docking + compositor-managed floating drag, no longer forcing XWayland!). However, tracker still shows occasional edge-case bugs (e.g., rare rapid-redock use-after-free crashes under Wayland). Must be tested on your specific compositor (Hyprland / KWin)! |
| **Workspace save/restore** | `saveState()` / `restoreState()` — rock-solid, built-in, compact binary blobs. | `saveState()` / `restoreState()` + named perspectives API — built for AE-style workspace switching. |
| **Custom title bars & Breeze styling** | Automatically inherits native **KDE Breeze** title bars and styling in `Follow System` mode with zero overrides. | Ships custom title bars and default CSS stylesheets; requires careful styling integration so it does not clash with native Breeze / `Iota Light` / `Iota Dark` (**External Fact:** Release 5.0 improved auto dark mode and CSS flexibility). |
| **Keyboard navigation & accessibility** | Built-in Qt `QAccessible` (AT-SPI2 / UIA) and standard focus chains. | Good standard widget compatibility inside docks; custom dock chrome/drop indicators have less mature screen-reader metadata than native Qt. |
| **High-DPI behavior** | Native Qt 6 fractional DPI handling. | Generally strong, though custom icon/tab-bar CSS padding needs verification at 125%–150%. |
| **Maintenance & Qt 6 support** | First-party Qt module — guaranteed support for the lifetime of Qt 6. | Actively maintained (`githubuser0xFFFF/Qt-Advanced-Docking-System`), Qt 5 & Qt 6 CI, Release 5.0 adds Auto-Hide & dark mode. |
| **Licensing & packaging** | `LGPL-3.0 / GPL-3.0` (bundled with `Qt6::Widgets`, zero extra dependency). | `LGPL-2.1-or-later` (fully compatible with Iota's `GPL-3.0-or-later`). Adds one small C++ `FetchContent` lib (or Arch AUR package). |

### 4.2 Recommendation: Native `QDockWidget` First Behind `WorkspaceDockManager`, With Bounded ADS Gate

- **Rejected Alternative A — Mandate ADS on Day 1:** Adds third-party Wayland redocking risk, custom titlebar styling friction against KDE Breeze, and an extra build dependency *before* our GL `PreviewRenderHost` and `ThemeManager` are even proven.
- **Rejected Alternative B — Permanently rule out ADS:** Native `QDockWidget` cannot float grouped/split panels together or replicate AE-style arbitrary nested splits cleanly on dual-monitor creative setups.
- **Recommended Strategy:**
  1. Define a thin, ~60-line **`WorkspaceDockManager`** interface inside `apps/studio_qt` (`registerPanel(id, title, widget, defaultArea)`, `showPanel`, `tabify`, `split`, `saveLayout`, `restoreLayout`, `resetPreset`, `panelVisibilityChanged`).
  2. Build **Phases 1–2** on **native `QDockWidget`** (zero extra dependency, guaranteed Breeze/Wayland/accessibility baseline).
  3. At the **end of Phase 1** (once `ViewportGLWidget` + `ThemeManager` exist), run a **time-boxed (~200 LOC, 1-branch) ADS 5.x prototype spike** testing the exact 5 pass/fail criteria below on **Hyprland Wayland**, **KDE Plasma Wayland (if available)**, and **Windows 11**.
  4. **Final decision gate before Phase 3/4 workspace persistence:**
     - **Promote ADS** if all 5 spike criteria pass cleanly.
     - **Stay on native `QDockWidget`** (or defer ADS to post-cutover) if Wayland redocking or Breeze/theme integration shows regressions.

### 4.3 ADS Prototype Spike — 5 Pass/Fail Criteria

1. **Hyprland/KDE Wayland stability:** 30 rapid drag-float-redock-tabify cycles (including floating the `ViewportGLWidget` panel) with zero crashes, freezes, or stuck grabs.
2. **Fractional DPI:** Moving a floated dock group containing 2 tabbed panels across 100% ↔ 150% displays preserves crisp geometry and readable tab bars.
3. **Theme parity:** `Follow System` (Breeze), `Iota Dark`, and `Iota Light` all render clean, readable dock titlebars and tabs with zero hardcoded white/black mismatches.
4. **Save/restore fidelity:** Saving and restoring 2 named perspectives (`Default`, `Shader & Code`) reproduces exact split ratios and floating monitor positions.
5. **Accessibility/focus:** `Tab` / keyboard shortcuts (`Space`, `Ctrl+K`, `F1`, `F4`, `F9`) continue routing reliably whether panels are docked, tabbed, or floating.

---

## 5. Updated Architecture Boundaries

### 5.1 Rejecting the Monolithic `EditorSession`

Rather than relocating all 6,031 LOC of `EditorApp` into one giant `EditorSession` class, **`libs/editor_core`** (pure C++20, zero Qt, zero ImGui, zero GLFW) is decomposed into **8 small, cohesive, single-responsibility services**:

| Service (`libs/editor_core`) | Single Responsibility | Existing Code Extracted From |
|---|---|---|
| `DocumentStore` | Owns `Project`, `CommandStack`, `currentProjectPath`, `projectDirty`, load/save/template lifecycle, and fine-grained change notifications (`projectReplaced`, `documentMutated`, `dirtyChanged`). | `editor_app.cpp:1465-1469`, `editor_app_io.cpp:39-439` |
| `SelectionModel` | Active composition/element multi-selection, anchor, viewport pinned composition ID/lock, timeline selected keyframes, clamping after edits/undo. | `editor_app.cpp:869-886, 906-911`; `hierarchy_panel.hpp:29-54` |
| `ClipboardService` | Serializes/deserializes `HierarchyClipboard` & `KeyframeClipboard` via an injected `ISystemClipboard` interface (ImGui implements with `ImGui::Get/SetClipboardText`; Qt implements with `QClipboard`). | `editor_app.cpp:888-904, 943-1035, 1156-1237` |
| `EditCommands` | Pure mutation functions returning undo labels/status: copy/cut/paste/duplicate/delete/precompose/nudge/split/trim/align layers, keyframe copy/paste/delete/EasyEase/jump/reveal/separate-Vec2, work area & markers. | `editor_app.cpp:913-1463` |
| `CommandRegistry` | Flat declarative registry (`id`, `label`, `category`, `defaultShortcut`, `enabledFn`, `executeFn`) shared by Qt menus, toolbars, context menus, shortcut customization, and the Command Palette (`Ctrl+K`). | `editor_app.cpp:688-867` + menu logic in `editor_app_panels.cpp:42+` |
| `PropertySchema` | Builds UI-agnostic `PropertyGroupDesc` / `PropertyFieldDesc` descriptors from `PropertyBag` + `PropertyDocs` + `ParsedTypeSpec`, plus inline effect stack ops and quick presets (`Bars`, `ShakeEffect`, `TwitchEffect`, `Lyrics`, HDR, SoundKeys). | `inspector_panel.cpp` metadata helpers + `editor_app_inspector.cpp:114-300+` |
| `TransportController` | Play/pause/stop/seek, frame stepping, work-area loop enforcement, target FPS & `visOffsetMs` calculation over `AudioEngine&`. | `editor_app.cpp:504-515, 814-836, 1316-1326` |
| `LiveBridgeTarget` | Implements `iota::mcp::LiveStudioTarget` over `DocumentStore`, `SelectionModel`, `TransportController`, and a tiny `IRenderBridge` interface (preview PNG, export, invalidate/reset). | `editor_app_io.cpp:610-927` (`EditorLiveStudioTarget`) |

### 5.2 Complete Layering Diagram

```mermaid
flowchart TB
    subgraph PRES["Presentation Layer (Platform-Specific)"]
        QT["apps/studio_qt (Desktop)<br/>Qt 6 Widgets · ThemeManager · WorkspaceDockManager<br/>PreviewRenderHost · ViewportGLWidget · ExportRenderRunner<br/>Custom QPainter Timeline / Graph / SoundKeys"]
        IMGUI["apps/studio (Wasm + Transition Fallback)<br/>Dear ImGui + GLFW / Emscripten"]
        AND["apps/android<br/>Kotlin + JNI (100% Isolated)"]
    end

    subgraph EC["libs/editor_core (Pure C++20 — Zero Qt / ImGui / GLFW)"]
        direction LR
        DS["DocumentStore"]
        SM["SelectionModel"]
        CB["ClipboardService"]
        CMD["EditCommands +<br/>CommandRegistry"]
        PS["PropertySchema"]
        TC["TransportController"]
        LB["LiveBridgeTarget"]
    end

    subgraph CORE["Existing UI-Agnostic Libraries (Unchanged in Format & Core Design)"]
        MOD["libs/model (.iota schema, PropertyDocs, CommandStack)"]
        PRE["libs/preset_io (I/O, ProjectLibrary)"]
        ENG["libs/engine (SceneRenderer, FontAtlas, ParticleForm)"]
        RHI["libs/rhi + libs/rhi_gl45 (proc resolver + defaultFbo) / libs/rhi_webgl2"]
        AUD["libs/audio + libs/dsp (miniaudio, SoundKeys, MVar)"]
        EXP["libs/export (VideoExportSession) · libs/script · libs/mcp · libs/discord · libs/core"]
    end

    QT --> EC
    IMGUI --> EC
    EC --> MOD
    EC --> PRE
    EC --> AUD
    EC --> EXP
    QT --> ENG
    QT --> RHI
    IMGUI --> ENG
    IMGUI --> RHI
    AND --> MOD
    AND --> PRE
    AND --> ENG
    AND --> RHI
    AND --> AUD
```

### 5.3 Strict Ownership Rules

- **Must live in `libs/editor_core`:** Pure data structures, edit operations, command IDs/metadata, selection rules, undo triggers, clipboard JSON codec, property schema & preset builders, transport/work-area rules, MCP target adapter. **Zero `#include <Q*>`, zero `imgui.h`, zero `GLFW/glfw3.h`.**
- **Must stay in `apps/studio_qt`:** `QApplication`, `StudioMainWindow`, `ThemeManager` (`QStyle`/`QPalette`/`EditorSurfaceTokens`), `WorkspaceDockManager`, `PreviewRenderHost`, `ViewportGLWidget`, `ExportRenderRunner`, `QAbstractItemModel` adapters, `QPainter` editors, `QFileDialog`, `QClipboard`, `QSettings`, `QSyntaxHighlighter`.
- **Must remain 100% Qt-independent:** All existing `libs/*` (`core`, `model`, `preset_io`, `script`, `dsp`, `audio`, `rhi`, `rhi_gl45`, `rhi_webgl2`, `engine`, `export`, `discord`, `mcp`), `apps/studio` (Emscripten Wasm), `apps/mcp`, `tests/iota_tests`, and `apps/android`.
- **How ImGui stays working during extraction:** In Phase 0, `EditorApp` gradually replaces its private member functions with thin one-line calls into `libs/editor_core` services after each micro-commit. Every commit must pass `ctest` on Linux/Windows and build cleanly under Emscripten before moving to the next service.

---

## 6. Revised Migration Roadmap

| Phase | Objectives | Key Gates / Dependencies | Exit Criteria |
|---|---|---|---|
| **Phase 0 — Decoupling & `libs/editor_core`** | 5 surgical RHI/engine fixes (`GlProcResolver`, `defaultFbo`, `shLyrics` leak, `FontAtlas` thread-safety guard, fence/flush hook) + extract the 8 small `libs/editor_core` services, wired back into `EditorApp`. | None. Zero Qt dependency added anywhere yet! | `ctest` (`iota_tests` + `iota_studio_smoke_test`) green on Linux/Windows; Wasm compiles; Android untouched & green. |
| **Phase 1 — Qt Shell, Theme & Offscreen Viewport** | Stand up opt-in `apps/studio_qt` (`IOTA_BUILD_QT_STUDIO=OFF` default). Implement `ThemeManager` (native `QStyle` + `Follow System`/`Iota Dark`/`Iota Light` + `EditorSurfaceTokens`), `WorkspaceDockManager` (native `QDockWidget`), `PreviewRenderHost`, thin `ViewportGLWidget`, and basic Open/Save/Play menus. | Phase 0 complete; Qt 6.5+ available (recommend Qt 6.8 LTS for CI/Windows/AppImage). **Exit gate:** Run the 5-criteria **ADS prototype spike** and all 6 OpenGL validation tests. | All 6 Section 3.6 GL/viewport tests pass; live theme switching works on KDE Breeze & Windows 11; **docking decision finalized** before Phase 3. |
| **Phase 2 — Core Editing UI & Independent Export** | `HierarchyView` (`QAbstractItemModel`), `AssetBrowserView` (CPU thumbnail cache), `PropertyInspectorWidget` (schema-driven via `PropertySchema` + `ScrubSpinBox`), `ExportRenderRunner` (independent worker-thread GL context + CoW snapshot) + `ExportVideoDialog`, `ProjectManagerDialog`, `PreferencesDialog`, and MCP `LiveBridgeHost` wired to `LiveBridgeTarget`. | Phase 1 complete. | Full non-timeline creation/editing/save/export workflow works; concurrent export survives closing/floating the viewport; MCP parity confirmed. |
| **Phase 3 — Timeline & SoundKeys** | Custom `QPainter` `TimelineWidget` (cached waveform/grid layers, dirty-rect playhead repaint, trim/slip/split, multi-key marquee & Alt-stretch, comp tabs, markers, work area, AE shortcuts) and `SoundKeysWidget`. | Phase 2 complete + docking decision locked. | Smooth 60 fps playback/scrubbing (`< 2 ms` UI paint) on 20+ layer / 50+ track projects; full shortcut parity. |
| **Phase 4 — Graph Editor, Code Editors, Workspaces & Cutover** | `GraphEditorWidget` (Value/Speed Bezier curves + Velocity dialog), `ShaderEditorWidget`/`ScriptEditorWidget` (`QPlainTextEdit` + GLSL/Lua `QSyntaxHighlighter`), `DocsWidget`, `CommandPaletteDialog` (`Ctrl+K`), customizable keymap, named workspace presets, packaging (`PKGBUILD`, AppImage + `linuxdeploy-plugin-qt`, Windows `windeployqt` + Inno Setup). | Phase 3 complete. | Feature parity checklist signed off; Linux AppImage/AUR and Windows Installer pass QA; ImGui retained for Wasm only. |

---

## 7. Remaining Risks & Unresolved Decisions

| Item | Status | Notes / Next Verification |
|---|---|---|
| **ADS vs. `QDockWidget` final choice** | **Unresolved (gated at end of Phase 1)** | Decided by the 5-criteria spike (Section 4.3) on Hyprland/KDE Wayland + Windows 11. |
| **Minimum Qt 6 version & Linux CI base** | **Unresolved (needed before Phase 1)** | Recommend **Qt 6.5+ minimum** (native `QStyleHints::colorScheme()`), with **Qt 6.8 LTS** in Windows/AppImage CI (note: `.github/workflows/release.yml:130` currently uses `ubuntu-22.04`, whose apt ships Qt 6.2.4 without `colorScheme()`). |
| **Shader/Lua code editor widget** | **Unresolved (needed before Phase 4)** | Validate whether `QPlainTextEdit` + line-number gutter + `QSyntaxHighlighter` suffices or if a small embeddable editor widget is warranted. |
| **Low-VRAM dual-context export memory** | **Assumption** | Extra ~30–40 MB for Export's unshared `Gl45RenderDevice` is negligible on modern desktop GPUs; confirm peak VRAM on 4K60 cubemap exports during Phase 2 and retain the optional low-VRAM fallback flag. |
| **Qt `QOpenGLContext` cross-context `GLsync` on all drivers** | **Assumption** | Standard OpenGL 3.2+/4.5 Core spec guarantees fence objects work in share groups; verify on AMD RADV/Mesa, NVIDIA proprietary, Intel ANV/i915, and Mesa `llvmpipe` during Phase 1 validation test #1 and #6. |
| **Non-Breeze Linux `QStyle` palette compliance** | **Unresolved minor edge case** | Validate the small style compatibility allow-list (`breeze`, `fusion`, `windows11`) against GNOME Adwaita/GTK and `qt6ct`+Kvantum during Phase 1 QA. |

---

## 8. Practical Phase 0 Implementation Proposal

Phase 0 requires **zero Qt dependencies**, **zero changes to `.iota`**, and **zero visual changes to users**. It can be landed as **5 small, independently reviewable commits/PRs**:

1. **Commit 0.1 — Surgical RHI & Engine Decoupling (`libs/rhi_gl45`, `libs/engine`)**
   - Add `GlProcResolver` overload to `Gl45RenderDevice::initialize()` (default GLFW wrapper preserved behind `IOTA_RHI_GL45_USE_GLFW`, default `ON`).
   - Add `Gl45RenderDevice::setDefaultFramebuffer(uint32_t)` (default `0`) and replace all 6 `BindFramebuffer(GL_FRAMEBUFFER, 0)` calls in `libs/rhi_gl45/src/gl45_device.cpp` (`1045`, `1138`, `1290`, `1600`, `1654`, `1708`).
   - Add `&impl_->shLyrics` to `SceneRenderer::shutdown()` (`libs/engine/src/scene_renderer.cpp:5752-5762`).
   - Guard `FcInitLoadConfigAndFonts()` with a mutex and COM-init `DWriteCreateFactory` safely on worker threads in `libs/engine/src/font_atlas.cpp`.
   - *Verify:* `ctest` passes (including `test_engine_gl` and `iota_studio_smoke_test`); add a tiny unit test confirming `Gl45RenderDevice` initializes cleanly via an explicit proc-resolver function pointer.

2. **Commit 0.2 — Scaffold `libs/editor_core` + `DocumentStore`, `SelectionModel`, `TransportController`**
   - Create `libs/editor_core/CMakeLists.txt` (pure C++20, links only `iota_core`, `iota_model`, `iota_preset_io`, `iota_audio` — never ImGui/GLFW/Qt).
   - Move project ownership/dirty/load/save helpers (`DocumentStore`), selection/lock state (`SelectionModel`), and play/seek/work-area loop helpers (`TransportController`).
   - Wire `EditorApp` to hold and delegate to these three services.
   - *Verify:* `ctest` + Emscripten Wasm build + Android Gradle build (`apps/android` untouched).

3. **Commit 0.3 — Extract `ClipboardService`, `EditCommands`, and `CommandRegistry`**
   - Introduce `ISystemClipboard` interface (ImGui adapter in `apps/studio`).
   - Extract layer & keyframe edit operations from `editor_app.cpp:913-1463` into `EditCommands` with unit tests in `tests/`.
   - Introduce `CommandRegistry` and migrate the shortcut table (`editor_app.cpp:688-867`) to look up command IDs.
   - *Verify:* Unit tests for `EditCommands` & `CommandRegistry` + `iota_studio_smoke_test`.

4. **Commit 0.4 — Extract `PropertySchema` & Inspector Preset Appliers**
   - Extract group/field schema descriptors, inline effect stack add/remove/reorder helpers, and quick-preset appliers out of `inspector_panel.cpp` and `editor_app_inspector.cpp`.
   - *Verify:* `iota_tests -tc="*PropertyDocs*"` and manual Inspector parity spot-check.

5. **Commit 0.5 — Extract `LiveBridgeTarget`**
   - Move `EditorLiveStudioTarget` out of `apps/studio/src/editor_app_io.cpp:610-927` into `libs/editor_core`, depending only on `DocumentStore`, `SelectionModel`, `TransportController`, and a minimal `IRenderBridge` interface.
   - *Verify:* `iota_tests -tc="*mcp*"` (with `IOTA_BUILD_MCP=ON`) passes cleanly.

**Once Commit 0.5 lands, Phase 1 (`apps/studio_qt`) can begin immediately with zero unresolved architectural ambiguity.**
