<script lang="ts">
	import { base } from '$app/paths';
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';
	import { SITE, ELEMENTS } from '$lib/data/site';

const contribUrl = `${SITE.repoUrl}/blob/main/CONTRIBUTING.md`;
const archUrl = `${SITE.repoUrl}/blob/main/docs/ARCHITECTURE.md`;

const depFlow = `apps/studio (ImGui + GLFW)   apps/mcp (stdio MCP)   tests/iota_tests (doctest)
         \\                         |                         /
          +------------------------+------------------------+
                                   |
        iota_preset_io   iota_engine (RHI + GL45/WebGL2)   iota_export (FFmpeg)
                 \\          /           \\                 /
                iota_model           iota_dsp        iota_audio
                      \\                 |             /
                       +---------- iota_core --------+`;
</script>

<Seo title="Contributing & Codebase Guide — Iota Studio Docs" />

<DocsShell>
<header>
    <div class="font-mono text-xs uppercase tracking-wider text-[var(--accent)]">Contributor Reference</div>
    <h1 class="mt-2 text-3xl font-bold text-[var(--ink)]">Contributing &amp; Codebase Architecture</h1>
    <p class="mt-2 text-sm leading-relaxed text-[var(--ink-secondary)]">
      Module boundaries, coding invariants, step-by-step extension checklists, and CI verification commands for contributing to Iota Studio.
    </p>
    <div class="mt-4 flex flex-wrap gap-3 text-xs">
      <a
        href={contribUrl}
        target="_blank"
        rel="noopener noreferrer"
        class="rounded-lg border border-cyan-500/40 bg-cyan-500/10 px-3 py-1.5 font-medium text-[var(--accent)] hover:bg-cyan-500/20"
      >
        CONTRIBUTING.md on GitHub →
      </a>
      <a
        href={archUrl}
        target="_blank"
        rel="noopener noreferrer"
        class="rounded-lg border border-[var(--border-strong)] bg-[var(--surface-solid)] px-3 py-1.5 font-medium text-[var(--ink)] hover:border-slate-500"
      >
        docs/ARCHITECTURE.md on GitHub →
      </a>
    </div>
  </header>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Library Dependency Overview</h2>
    <p class="text-xs leading-relaxed text-[var(--ink-secondary)]">
      All core engine, DSP, model, serialization, and export logic lives in UI-agnostic C++20 static libraries under <code class="font-mono text-[var(--accent)]">libs/</code>, keeping the Desktop app, WebAssembly browser runtime, <code class="font-mono">iota_mcp</code> server, and automated tests aligned.
    </p>
    <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{depFlow}</code></pre>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Critical Invariants &amp; Enforced Rules</h2>
    <div class="grid gap-3 sm:grid-cols-2 text-xs">
      <div class="rounded-xl border border-[var(--border)] bg-[#0d121c] p-4">
        <h3 class="font-semibold text-[var(--ink)]">100% PropertyDocs Coverage</h3>
        <p class="mt-1.5 leading-relaxed text-[var(--ink-secondary)]">
          <code class="font-mono text-[var(--accent)]">test_property_docs.cpp</code> fails CI if any default property key or <code class="font-mono">groupTag</code> on an addable element or composition lacks a matching <code class="font-mono">PropertyDoc</code> / <code class="font-mono">GroupDoc</code> in <code class="font-mono">libs/model/src/property_docs.cpp</code>.
        </p>
      </div>
      <div class="rounded-xl border border-[var(--border)] bg-[#0d121c] p-4">
        <h3 class="font-semibold text-[var(--ink)]">Dual OpenGL 4.5 + WebGL2 Shaders</h3>
        <p class="mt-1.5 leading-relaxed text-[var(--ink-secondary)]">
          Built-in shaders in <code class="font-mono text-[var(--accent)]">builtin_shaders.hpp</code> use <code class="font-mono">#version 450 core</code> and are translated at runtime by <code class="font-mono">adaptGlslToEs300()</code> for WebGL2. Keep loop bounds constant and avoid desktop-only qualifiers.
        </p>
      </div>
      <div class="rounded-xl border border-[var(--border)] bg-[#0d121c] p-4">
        <h3 class="font-semibold text-[var(--ink)]">Deterministic Export Evaluation</h3>
        <p class="mt-1.5 leading-relaxed text-[var(--ink-secondary)]">
          Evaluators such as <code class="font-mono">ShakeEffect</code> and <code class="font-mono">TwitchEffect</code> use stateless seed hashing so live preview and offline FFmpeg export produce identical frames. Clear any temporal caches inside <code class="font-mono">SceneRenderer::resetSimulation()</code>.
        </p>
      </div>
      <div class="rounded-xl border border-[var(--border)] bg-[#0d121c] p-4">
        <h3 class="font-semibold text-[var(--ink)]">Clean Platform &amp; Template Hygiene</h3>
        <p class="mt-1.5 leading-relaxed text-[var(--ink-secondary)]">
          Keep OS/browser APIs inside <code class="font-mono">platform_desktop.cpp</code> / <code class="font-mono">platform_web.cpp</code>. Strip private <code class="font-mono">audioPath</code> entries and unused local files from any <code class="font-mono">assets/templates/*.iota</code> archive before committing.
        </p>
      </div>
    </div>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Recipe: Adding a New Built-in Effect or Element</h2>
    <ol class="list-decimal space-y-2 pl-5 text-xs leading-relaxed text-[var(--ink-secondary)]">
      <li><strong class="text-[var(--ink)]">Model enum &amp; defaults:</strong> Add the <code class="font-mono">ElementType</code> value in <code class="font-mono">libs/model/include/iota/model/scene.hpp</code>, then wire <code class="font-mono">elementTypeFromString</code>, <code class="font-mono">elementTypeToString</code>, <code class="font-mono">addableElementTypes()</code>, <code class="font-mono">assignAssetToElement()</code>, and <code class="font-mono">createDefaultElement()</code> in <code class="font-mono">libs/model/src/scene.cpp</code>.</li>
      <li><strong class="text-[var(--ink)]">Property &amp; UI Docs:</strong> Document every key, group tag, and element description in <code class="font-mono">libs/model/src/property_docs.cpp</code>.</li>
      <li><strong class="text-[var(--ink)]">Engine Evaluator &amp; Shader:</strong> Put deterministic CPU evaluation in <code class="font-mono">libs/engine/</code> (registering new <code class="font-mono">.cpp</code> files in <code class="font-mono">libs/engine/CMakeLists.txt</code>), add the shader to <code class="font-mono">builtin_shaders.hpp</code>, and dispatch rendering inside <code class="font-mono">scene_renderer.cpp</code>.</li>
      <li><strong class="text-[var(--ink)]">Studio UI, MCP &amp; Site Docs:</strong> Register the element in <code class="font-mono">hierarchy_panel.cpp</code>, <code class="font-mono">asset_browser_panel.cpp</code>, optional Inspector presets in <code class="font-mono">editor_app.cpp</code>, <code class="font-mono">libs/mcp/src/tool_registry.cpp</code>, and <code class="font-mono">ELEMENTS</code> in <code class="font-mono">web/src/data/site.ts</code>.</li>
      <li><strong class="text-[var(--ink)]">Tests:</strong> Add unit tests in <code class="font-mono">tests/</code> and a headless GL rendering subcase in <code class="font-mono">tests/test_engine_gl.cpp</code>.</li>
    </ol>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Verification Commands</h2>
    <p class="text-xs leading-relaxed text-[var(--ink-secondary)]">
      Run both the desktop test suite (including Mesa software GL 4.5, which mirrors Linux GitHub Actions CI) and the WebAssembly/SvelteKit checks before opening a PR:
    </p>
    <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{`# 1. Build & run full CTest suite (matches Linux CI Mesa llvmpipe environment)
cmake --preset linux-gcc-ninja-release-mcp
cmake --build --preset linux-release-mcp --parallel
xvfb-run -a -s "-screen 0 1280x720x24" \\
  env LIBGL_ALWAYS_SOFTWARE=1 MESA_GL_VERSION_OVERRIDE=4.5 MESA_GLSL_VERSION_OVERRIDE=450 \\
  ctest --preset linux-release-mcp --output-on-failure

# 2. Verify WebAssembly compilation (see Building guide for emsdk setup)
cmake --build --preset wasm-emscripten-release --target iota_studio

# 3. Verify SvelteKit website types & static bundle
pnpm --dir web run check && pnpm --dir web run build`}</code></pre>
    <p class="text-xs text-[var(--ink-muted)]">
      See the <a href="{base}/docs/building/" class="text-[var(--accent)] hover:underline">Building &amp; Architecture page</a> for Windows PowerShell commands, Inno Setup installers, and Arch/AppImage packaging scripts.
    </p>
  </section>
</DocsShell>
