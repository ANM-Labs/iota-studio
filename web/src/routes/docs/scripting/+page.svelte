<script lang="ts">
	import { base } from '$app/paths';
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';

const starters = [
  ['retime_outro.lua', 'Shifts outro keyframes, markers, and trimmed layer out-points to match the loaded audio.duration(), and updates the work area end.'],
  ['fit_to_audio.lua', 'Sets the work area to [0, audio.duration()] and extends full-track layers to match the new song length.'],
  ['markers_from_bpm.lua', 'Drops timeline markers every N bars from a BPM + start offset for syncing drops, shakes, and cuts.'],
  ['shift_after_playhead.lua', 'Shifts all keyframes and markers at or after audio.time() by a signed offset (+ / - seconds).'],
  ['batch_accent_color.lua', 'Applies an RGBA accent color across Bars, ParticleForm, Particles, and Text layers in one click.'],
  ['scene_summary.lua', 'Read-only diagnostic logging project, audio, compositions, layers, and keyframe tracks to the Script Console.'],
];

const automationApi = [
  ['audio.duration(), time(), sampleRate(), channels(), title()', 'Read loaded audio track duration, current playhead seconds, sample rate, channel count, and title.'],
  ['project.workArea() / setWorkArea(start, end [, loop])', 'Query or update the timeline work area bounds and loop toggle.'],
  ['project.markers() / addMarker(t, label [, color]) / shiftMarkers(fromT, dt) / clearMarkers()', 'Inspect, add, shift, or clear timeline markers.'],
  ['project.comp([idxOrName]) / compCount() / mainCompIndex() / activeCompIndex()', 'Access a composition object (1-based index, name, or stable ID).'],
  ['comp:layers(), layerCount(), findLayer(name), addLayer(type)', 'Iterate, search, or insert layers inside a composition.'],
  ['layer:inPoint(), outPoint(), setInPoint(t), setOutPoint(t), visible(), setVisible(b)', 'Read or edit layer timeline trim bounds and visibility.'],
  ['layer:get(key), set(key, val), setColor(key, r, g, b [, a]), setVec2(key, x, y)', 'Read or modify layer properties, colors, Vec2s, and shaderCode()/setShaderCode(src).'],
  ['keyframes.shift(fromT, dt [, comp]), scale(startT, endT, newEndT [, comp]), set(...), clear(...)', 'Retime, stretch, upsert, or remove keyframe tracks across compositions.'],
  ['log(...), print(...), warn(...)', 'Write info or warning lines to the Script Editor Console.'],
];

const liveCtxApi = [
  ['ctx.time, ctx.dt, ctx.duration, ctx.progress', 'Current time (s), frame delta (s), track duration (s), and normalized progress [0..1].'],
  ['ctx.beat, ctx.r1, ctx.r2, ctx.r3', 'Live smoothed beat envelope and SoundKeys bands R1 (bass), R2 (mids), R3 (highs).'],
  ['ctx.isPlaying, ctx.isExporting, ctx.workAreaStart, ctx.workAreaEnd', 'Playback/export state flags and work area bounds.'],
  ['ctx.barCount, ctx:bar(i)', 'Number of spectrum bars and 1-based smoothed spectrum magnitude lookup.'],
  ['ctx.markerCount, ctx:currentSection(), ctx:nextMarker()', 'Current marker label and (timeUntil, label) of the next upcoming marker.'],
  ['ctx.title, ctx.artist, ctx.album', 'Current audio track title, artist, and album metadata strings.'],
  ['ctx.lyric, ctx.nextLyric, ctx.lyricProgress', 'Active synced lyric line, upcoming line, and normalized line progress [0..1] from the first visible Lyrics layer.'],
  ['shader.setFloat(name, v), setVec2(name, x, y), setVec4(name, x, y, z, w), setInt(name, v)', 'Upload custom uniforms directly into every GLSL CustomShader pass on the current frame.'],
  ['text.set(layerName, str), text.typewrite(str, progress [, cursor])', 'Override any Text layer string per frame and slice UTF-8 text cleanly on codepoint boundaries with an optional cursor.'],
];

const retimeExample = `-- Retime Outro to Audio Duration
local outro_window = 5.0
local wa_start, wa_end, wa_loop = project.workArea()
local new_end = audio.duration()

local delta = new_end - wa_end
local threshold = math.max(0.0, wa_end - outro_window)
local shifted_kf = keyframes.shift(threshold, delta)
local shifted_mk = project.shiftMarkers(threshold, delta)
project.setWorkArea(wa_start, new_end, wa_loop)

log(string.format("Retimed outro by %+.2fs (%d keyframes, %d markers)", delta, shifted_kf, shifted_mk))`;

const liveLuaExample = `-- Live Shader Hook (saved inside your .iota project)
function on_frame(ctx)
  local outro = 0.0
  if ctx.duration > 5.0 and ctx.time > (ctx.duration - 5.0) then
    outro = math.min(1.0, (ctx.time - (ctx.duration - 5.0)) / 5.0)
  end
  shader.setFloat("u_outro", outro)
  shader.setFloat("u_energy", ctx.beat * 0.5 + ctx.r1 * 0.5)
end`;

const liveGlslExample = `uniform sampler2D u_texture;
uniform float u_outro;   // Driven every frame by Lua on_frame(ctx)
uniform float u_energy;  // Combined beat + SoundKeys R1

in vec2 v_uv;
out vec4 iota_FragColor;

void main() {
  vec4 col = texture(u_texture, v_uv);
  col.rgb *= (1.0 - u_outro) * (1.0 + 0.25 * u_energy);
  iota_FragColor = col;
}`;
</script>

<Seo title="Lua 5.4 Scripting - Iota Studio Docs" />

<DocsShell>
<header>
    <div class="font-mono text-xs uppercase tracking-wider text-[var(--accent)]">Scripting &amp; Automation</div>
    <h1 class="mt-2 text-3xl font-bold text-[var(--ink)]">Lua 5.4 Scripting &amp; Live Shader Hook</h1>
    <p class="mt-2 text-sm leading-relaxed text-[var(--ink-secondary)]">
      Iota Studio embeds a sandboxed <strong>Lua 5.4</strong> runtime (<code class="font-mono">libs/script</code>) for both
      one-shot project automation scripts and live per-frame uniforms fed directly into GLSL{' '}
      <a href="{base}/docs/shaders/" class="text-[var(--accent)] hover:underline">CustomShaders</a>.
    </p>
  </header>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Scripts Folder &amp; Bundled Starters</h2>
    <p class="text-sm leading-relaxed text-[var(--ink-secondary)]">
      Open <strong>Scripts → Open Script Editor…</strong> (or <strong>View → Script Editor</strong>). On first use, Studio asks you
      to pick a scripts folder (persisted in preferences) and optionally installs 6 starter scripts. Running any script from
      the <strong>Scripts</strong> menu mutates the live project with single-step <code class="font-mono">Ctrl+Z</code> Undo and
      automatic snapshot rollback if an error occurs.
    </p>
    <div class="divide-y divide-[var(--border)] rounded-xl border border-[var(--border)] bg-[#0d121c]">
      {#each starters as [name, desc]}
          <div class="px-4 py-3">
            <code class="font-mono text-xs font-semibold text-[var(--accent)]">{name}</code>
            <p class="mt-1 text-xs text-[var(--ink-secondary)]">{desc}</p>
          </div>
        {/each}
    </div>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Automation API Reference</h2>
    <p class="text-xs leading-relaxed text-[var(--ink-muted)]">
      Indices in Lua are 1-based. Execution runs in a sandboxed VM (<code class="font-mono">io</code>,{' '}
      <code class="font-mono">os</code>, <code class="font-mono">dofile</code>, <code class="font-mono">loadfile</code>, and{' '}
      <code class="font-mono">load</code> stripped) with a 1,000,000-instruction safety budget.
    </p>
    <div class="divide-y divide-[var(--border)] rounded-xl border border-[var(--border)] bg-[#0d121c]">
      {#each automationApi as [sig, desc]}
          <div class="px-4 py-3">
            <code class="font-mono text-xs font-semibold text-[var(--accent)]">{sig}</code>
            <p class="mt-1 text-xs text-[var(--ink-secondary)]">{desc}</p>
          </div>
        {/each}
    </div>
    <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{retimeExample}</code></pre>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Live Shader Hook (<code class="font-mono text-[var(--accent)]">on_frame(ctx)</code>)</h2>
    <p class="text-sm leading-relaxed text-[var(--ink-secondary)]">
      Switch to the <strong>Live Shader Hook (on_frame)</strong> tab in Script Editor and click <strong>Apply Live (Ctrl+Enter)</strong>.
      The script is saved inside your <code class="font-mono">.iota</code> project and runs once per frame in both live preview
      and fixed-timestep offline MP4 export (200,000-instruction per-frame budget).
    </p>
    <div class="divide-y divide-[var(--border)] rounded-xl border border-[var(--border)] bg-[#0d121c]">
      {#each liveCtxApi as [sig, desc]}
          <div class="px-4 py-3">
            <code class="font-mono text-xs font-semibold text-indigo-200">{sig}</code>
            <p class="mt-1 text-xs text-[var(--ink-secondary)]">{desc}</p>
          </div>
        {/each}
    </div>
    <div class="grid gap-4 lg:grid-cols-2">
      <div>
        <div class="mb-1.5 font-mono text-xs text-[var(--ink-muted)]">Lua (Live Shader Hook)</div>
        <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{liveLuaExample}</code></pre>
      </div>
      <div>
        <div class="mb-1.5 font-mono text-xs text-[var(--ink-muted)]">GLSL (CustomShader)</div>
        <pre class="overflow-x-auto rounded-xl border border-[var(--border)] bg-[#080b11] p-4 font-mono text-xs leading-relaxed text-[var(--ink)]"><code>{liveGlslExample}</code></pre>
      </div>
    </div>
  </section>
</DocsShell>
