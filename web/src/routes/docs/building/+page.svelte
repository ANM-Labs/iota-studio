<script lang="ts">
	import { base } from '$app/paths';
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';
	import SystemRequirements from '$lib/components/SystemRequirements.svelte';

const treeText = `.
├── apps/
│   ├── studio/       # Dear ImGui docking editor (Desktop GL4.5 + WebAssembly WebGL2)
│   ├── android/      # Kotlin + Jetpack Compose + GLES 3.0 Android app (JNI bridge)
│   └── mcp/          # Opt-in stdio MCP server (iota_mcp) for AI co-creation & Live Bridge
├── libs/
│   ├── core/         # Math types, color codecs (ARGB/HSLA), ZIP, procedural textures, update checker
│   ├── model/        # Decoupled scene graph, PropertyBag, ProjectMetadata, MVar modes, Undo/Redo stack
│   ├── preset_io/    # .iota / .viz / .json serialization, starter templates, ProjectLibrary registry
│   ├── script/       # Sandboxed Lua 5.4 automation engine & per-frame on_frame(ctx) live shader hook
│   ├── dsp/          # Waveform/kissfft/DFT analysis, SoundKeys bands, attack/release, splines
│   ├── audio/        # Audio decoding (FFmpeg/miniaudio/WebAudio) and playback clock
│   ├── rhi/          # Backend-agnostic Rendering Hardware Interface (IRenderDevice)
│   ├── rhi_gl45/     # Desktop OpenGL 4.5 Core backend (RGBA8 & RGBA16F targets, float readback)
│   ├── rhi_webgl2/   # Browser WebGL2 / GLES 3.0 backend with HDR16F + GLSL ES 3.00 transpiler
│   ├── engine/       # GPU scene composer, HDR Bloom/Tonemap, ParticleSystem, ShakeEffect, TwitchEffect, FontAtlasCache
│   ├── export/       # Deterministic fixed-timestep offscreen renderer -> FFmpeg MP4 video exporter
│   ├── discord/      # Optional Discord Social SDK Rich Presence integration
│   └── mcp/          # Shared MCP tool registry, schemas, and Named Pipe / Unix Socket IPC
├── assets/
│   ├── fonts/        # Bundled Noto Sans & Noto Sans Mono fonts for WebAssembly preloading
│   └── templates/    # manifest.json + cleaned starter .iota templates (lazy-fetched on Web)
├── docs/             # ARCHITECTURE.md (codebase & extension guide), MCP.md, CROSS_PLATFORM_AUDIT.md
├── installer/        # Windows Inno Setup 6 scripts & build_installer.ps1
├── packaging/        # Linux release bundler (tar.gz / AppImage) and Arch Linux PKGBUILD
├── tests/            # Automated doctest suite (DSP, SoundKeys, ParticleSystem, Shake, Twitch, IO, GL4.5)
├── web/              # Multi-page SvelteKit 2 (Svelte 5) + Tailwind CSS v4 website, GLSL Palette Manager & Web Studio
└── CONTRIBUTING.md   # Contributor guidelines, coding invariants, and CI verification checklist`;

const stack = [
  ['Language & Build', 'C++20, CMake 3.24+, Ninja (CMakePresets.json), MSVC x64 (Windows) / GCC & Clang (Linux) / Android NDK 27 / Emscripten 7.0+ (Web)'],
  ['UI & Windowing', 'Dear ImGui (v1.93.0-docking, IMGUI_USE_WCHAR32), GLFW 3.4 (contrib.glfw3 on Web), Jetpack Compose (Android)'],
  ['Scripting', 'Lua 5.4 (sandboxed automation macros & per-frame live shader hook)'],
  ['Typography', 'DirectWrite (Windows), FreeType + HarfBuzz + Fontconfig (Linux), stb_truetype + Noto Sans (Web)'],
  ['Graphics', 'OpenGL 4.5 Core & WebGL2 (GLES 3.0) via iota_rhi + GLM 1.0.1'],
  ['Audio Playback & DSP', 'miniaudio (WASAPI / PipeWire / PulseAudio / ALSA / WebAudio), kissfft (float), custom DFT filterbank'],
  ['Media & Networking', 'FFmpeg / ffprobe (PATH on desktop), Browser decodeAudioData (Web), miniz, nlohmann/json, stb, WinHTTP / libcurl'],
  ['Testing & Web', 'doctest (v2.4.12), SvelteKit 2 (Svelte 5) + Tailwind CSS v4 (GitHub Pages)'],
];
</script>

<Seo title="Building, Architecture & Requirements - Iota Studio Docs" />

<DocsShell>
<header>
    <div class="font-mono text-xs uppercase tracking-wider text-[var(--accent)]">Developer Reference</div>
    <h1 class="mt-2 text-3xl font-bold text-[var(--ink)]">Building, Architecture &amp; System Requirements</h1>
    <p class="mt-2 text-sm leading-relaxed text-[var(--ink-secondary)]">
      Complete system requirements, modular repository layout, tech stack, and native/WebAssembly build and packaging instructions.
    </p>
  </header>

  <SystemRequirements />

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Architecture &amp; Directory Layout</h2>
    <p class="text-sm leading-relaxed text-[var(--ink-secondary)]">
      Core logic lives in UI-agnostic C++20 libraries under <code class="font-mono text-[var(--accent)]">libs/</code>, shared identically by the desktop app, browser WebAssembly build, headless MCP server, and automated test suite.
    </p>
    <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{treeText}</code></pre>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Tech Stack</h2>
    <div class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#0d121c]">
      <table class="w-full border-collapse text-left text-xs">
        <tbody class="divide-y divide-[var(--border)] text-[var(--ink-secondary)]">
          {#each stack as [area, tech]}
              <tr>
                <td class="whitespace-nowrap px-4 py-2.5 font-semibold text-[var(--ink)]">{area}</td>
                <td class="px-4 py-2.5 leading-relaxed">{tech}</td>
              </tr>
            {/each}
        </tbody>
      </table>
    </div>
    <p class="text-xs text-[var(--ink-muted)]">Third-party C/C++ libraries are fetched automatically at configure time via CMake <code class="font-mono">FetchContent</code>.</p>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Windows x64 Build, Tests &amp; Installer</h2>
    <p class="text-xs leading-relaxed text-[var(--ink-secondary)]">
      Requires <strong>Visual Studio 2022</strong> (or Build Tools x64), <strong>CMake 3.24+</strong>, <strong>Ninja</strong>, and optional <code class="font-mono">ffmpeg.exe</code> / <code class="font-mono">ffprobe.exe</code> on <code class="font-mono">PATH</code>. From any plain PowerShell window:
    </p>
    <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{`.\\build.ps1                       # Release build
.\\build.ps1 -Test                 # Release build + tests + smoke test
.\\build.ps1 -Preset release-mcp   # MCP edition (includes iota_mcp.exe)
.\\build.ps1 -Run                  # Build, then launch Iota Studio

# Or manually from a VS 2022 Developer Command Prompt:
cmake --preset windows-msvc-ninja-release
cmake --build --preset release --parallel

# Run headless OpenGL smoke test:
.\\build\\release\\apps\\studio\\iota_studio.exe --smoke-test

# Run automated tests (exclude external preset fixture cases if unavailable):
.\\build\\release\\tests\\iota_tests.exe "-tce=*APK presets*,*built-in presets*"`}</code></pre>
    <p class="text-xs leading-relaxed text-[var(--ink-secondary)]">
      With <strong>Inno Setup 6</strong> installed, package Windows installers into <code class="font-mono">build\installer\</code> (supports optional automated FFmpeg download/bundling or silent flags <code class="font-mono">/INSTALLFFMPEG</code> / <code class="font-mono">/NOFFMPEG</code>):
    </p>
    <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{`.\\installer\\build_installer.ps1                # Standard installer
.\\installer\\build_installer.ps1 -Variant Mcp   # MCP edition installer
.\\installer\\build_installer.ps1 -Variant All   # Both installers`}</code></pre>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Linux Build, Tests &amp; Packaging</h2>
    <p class="text-xs leading-relaxed text-[var(--ink-secondary)]">
      See the <a href="{base}/docs/linux/" class="text-[var(--accent)] hover:underline">Linux &amp; Wayland Guide</a> for full distro package commands (<code class="font-mono">apt</code> / <code class="font-mono">pacman</code>).
    </p>
    <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{`cmake --preset linux-gcc-ninja-release        # or linux-gcc-ninja-release-mcp
cmake --build --preset linux-release --parallel
ctest --preset linux-release --output-on-failure

# Stage or install locally (binary, .desktop, AppStream metainfo, icon):
cmake --install build/linux-release --prefix ~/.local

# Build portable Linux release tarballs and AppImages:
./packaging/linux/build_release.sh --variant all --appimage

# Arch Linux PKGBUILD (pass IOTA_BUILD_MCP=ON for MCP Live Bridge):
cd packaging/arch && makepkg -si`}</code></pre>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">WebAssembly (Browser Edition) &amp; Website</h2>
    <p class="text-xs leading-relaxed text-[var(--ink-secondary)]">
      With the Emscripten SDK (<code class="font-mono">7.0.1</code>) sourced and <code class="font-mono">pnpm</code> (v12+) installed:
    </p>
    <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{`source ~/emsdk/emsdk_env.sh
cmake --preset wasm-emscripten-release
cmake --build --preset wasm-emscripten-release --target iota_studio

# Stage Wasm output + templates into SvelteKit and build/preview the full site:
mkdir -p web/public/studio/templates
cp build/wasm-release/apps/studio/iota_studio.{js,wasm,data} web/public/studio/
cp assets/templates/* web/public/studio/templates/
pnpm --dir web install
pnpm --dir web run dev       # http://localhost:4321/iota-studio/`}</code></pre>
  </section>
</DocsShell>
