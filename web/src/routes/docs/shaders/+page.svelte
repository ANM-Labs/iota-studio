<script lang="ts">
	import { base } from '$app/paths';
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';

const uniforms = [
  ['uniform sampler2D u_texture;', 'Bound TargetImage texture or captured canvas-below framebuffer (composition:0).'],
  ['uniform sampler2D u_texture1; // ..u_texture3', 'Optional secondary texture / composition inputs bound via TargetImage1, TargetImage2, and TargetImage3.'],
  ['uniform sampler2D u_spectrumTex;', 'Live 256×2 R32F audio texture: row 0 = FFT spectrum magnitudes, row 1 = time-domain waveform.'],
  ['uniform sampler2D u_prevFrame;', 'Stateful ping-pong feedback framebuffer containing this shader layer\'s previous frame output.'],
  ['uniform float u_time;', 'Elapsed visualizer time in seconds (continuous during playback and export).'],
  ['uniform vec2 u_resolution;', 'Active composition render target dimensions in pixels (width, height).'],
  ['uniform float u_beat;', 'Current beat detector envelope signal [0..1+].'],
  ['uniform vec4 u_soundKeys;', '(R1 = Bass, R2 = Mids, R3 = Highs, W = Beat) from the active SoundKeys layer.'],
];

const sampleShader = `#version 450 core

in vec2 v_uv;
in vec4 v_color;
out vec4 iota_FragColor;

uniform sampler2D u_texture;
uniform float u_time;
uniform vec2 u_resolution;
uniform float u_beat;
uniform vec4 u_soundKeys;

const vec3 CYAN = vec3(0.0800, 0.5800, 0.6800);

void main() {
  vec4 base = texture(u_texture, v_uv);
  float pulse = clamp(u_soundKeys.x * 0.65 + u_beat * 0.35, 0.0, 1.5);
  base.rgb += CYAN * pulse * 0.15;
  iota_FragColor = base * v_color;
}`;
</script>

<Seo title="Custom GLSL 450 Shaders - Iota Studio Docs" />

<DocsShell>
<header>
    <div class="font-mono text-xs uppercase tracking-wider text-indigo-300">Shaders &amp; Palettes</div>
    <h1 class="mt-2 text-3xl font-bold text-[var(--ink)]">Custom GLSL 450 Shaders</h1>
    <p class="mt-2 text-sm leading-relaxed text-[var(--ink-secondary)]">
      Write generator shaders or canvas-below Post-FX passes directly inside Iota Studio's live Shader Editor, backed by OpenGL 4.5 Core Profile.
    </p>
  </header>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Standard Uniforms</h2>
    <div class="divide-y divide-[var(--border)] rounded-xl border border-[var(--border)] bg-[#0d121c]">
      {#each uniforms as [sig, desc]}
          <div class="px-4 py-3">
            <code class="font-mono text-xs font-semibold text-[var(--accent)]">{sig}</code>
            <p class="mt-1 text-xs text-[var(--ink-secondary)]">{desc}</p>
          </div>
        {/each}
    </div>
    <p class="text-xs leading-relaxed text-[var(--ink-secondary)]">
      Need custom per-frame uniforms (such as outro fades or section progress)? Use{' '}
      <a href="{base}/docs/scripting/" class="font-medium text-[var(--accent)] hover:underline">
        Lua 5.4 Live Shader Hooks (<code class="font-mono">on_frame(ctx)</code>) →
      </a>
    </p>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Canvas-Below Post-FX (<code class="font-mono text-[var(--accent)]">composition:0</code>)</h2>
    <p class="text-sm leading-relaxed text-[var(--ink-secondary)]">
      Set <code class="font-mono text-[var(--accent)]">TargetImage</code> to <code class="font-mono text-[var(--accent)]">composition:0</code> inside a composition to snapshot everything drawn below the <code class="font-mono">CustomShader</code> layer into <code class="font-mono">u_texture</code> - ideal for chromatic aberration, CRT scanlines, shockwaves, and film grain.
    </p>
    <p class="text-xs leading-relaxed text-[var(--ink-muted)]">
      Legacy shaders without a <code class="font-mono">#version</code> directive (or using GLSL ES / 1.x headers) are automatically upgraded to <code class="font-mono">#version 450 core</code> (mapping <code class="font-mono">varying</code> → <code class="font-mono">in</code>, <code class="font-mono">texture2D</code> → <code class="font-mono">texture</code>, and <code class="font-mono">gl_FragColor</code> → <code class="font-mono">iota_FragColor</code>).
    </p>
  </section>

  <section class="space-y-3">
    <div class="flex flex-wrap items-center justify-between gap-2">
      <h2 class="text-xl font-semibold text-[var(--ink)]">Starter Fragment Shader &amp; Palette Workflow</h2>
      <a href="{base}/palette/" class="text-xs font-medium text-indigo-300 hover:underline">
        Open GLSL Palette Manager →
      </a>
    </div>
    <p class="text-xs leading-relaxed text-[var(--ink-secondary)]">
      Top-of-file <code class="font-mono text-[var(--accent)]">const vec3</code> declarations can be copied into the{' '}
      <a href="{base}/palette/" class="text-indigo-300 hover:underline">GLSL Palette Manager</a> (accessible inside Studio via{' '}
      <strong>Shader Editor → Options → Open GLSL Palette Manager (Web)...</strong>) to edit OKLab, linear RGB, or sRGB stops visually.
    </p>
    <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{sampleShader}</code></pre>
  </section>
</DocsShell>
