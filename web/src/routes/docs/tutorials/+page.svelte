<script lang="ts">
	import { base } from '$app/paths';
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';

const luaProgressHook = `function on_frame(ctx)
  -- Drives any CustomShader declaring: uniform float u_trackProgress;
  shader.setFloat("u_trackProgress", ctx.progress)
  shader.setFloat("u_energy", ctx.beat * 0.5 + ctx.r1 * 0.5)

  -- Optional: type out the song title on a Text layer named "Intro Song Title"
  if #ctx.title > 0 then
    local p = math.min(1.0, math.max(0.0, (ctx.time - 2.0) / 3.5))
    local cursor = ((ctx.time % 0.56) < 0.36) and "|" or ""
    text.set("Intro Song Title", text.typewrite(ctx.title, p, cursor))
  end
end`;
</script>

<Seo title="Tutorials & Recipes" />

<DocsShell>
<div>
    <p class="text-xs font-semibold uppercase tracking-wider text-cyan-400">Guides &amp; Integrations</p>
    <h1 class="mt-2 text-3xl font-bold tracking-tight text-[var(--ink)]">Tutorials &amp; Practical Recipes</h1>
    <p class="mt-3 text-[var(--ink-secondary)]">
      Hands-on workflows covering Iota Studio's core features. More step-by-step guides and video walkthroughs will be
      added here as new features land.
    </p>
  </div>

  <section class="space-y-4 rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-6">
    <div class="flex flex-wrap items-center justify-between gap-2">
      <h2 class="text-xl font-semibold text-[var(--ink)]">1. Build a Punchy SoundKeys Visualizer</h2>
      <span class="rounded-full bg-cyan-500/15 px-3 py-1 text-xs font-medium text-[var(--accent)]">Beginner · 5 min</span>
    </div>
    <ol class="list-decimal space-y-2 pl-5 text-sm text-[var(--ink-secondary)]">
      <li>Load an audio track via the <strong class="text-[var(--ink)]">Audio &amp; Timeline</strong> panel and add a <strong class="text-[var(--ink)]">SoundKeys</strong> layer to Composition 0.</li>
      <li>Open the <strong class="text-[var(--ink)]">SoundKeys</strong> panel and position <strong class="text-[var(--ink)]">Range 1 (R1)</strong> over the sub-bass kick frequencies (~40–140 Hz) with <code class="text-[var(--accent)]">Falloff: Exponential</code>.</li>
      <li>Select your logo or circular <strong class="text-[var(--ink)]">Bars</strong> layer, expand <strong class="text-[var(--ink)]">Audio Scale Modulation (measureScale)</strong>, and choose <code class="text-[var(--accent)]">SoundKeys1</code> with a small positive amount (<code class="text-[var(--accent)]">0.08–0.14</code>).</li>
      <li>Add a <strong class="text-[var(--ink)]">ShakeEffect</strong> above your scene with <code class="text-[var(--accent)]">TargetImage = composition:0</code> and bind its amplitude to <code class="text-[var(--accent)]">SoundKeys1</code> for drop-synced camera shake.</li>
    </ol>
  </section>

  <section class="space-y-4 rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-6">
    <div class="flex flex-wrap items-center justify-between gap-2">
      <h2 class="text-xl font-semibold text-[var(--ink)]">2. Add Synced Karaoke Lyrics (<code class="text-[var(--accent)]">.lrc</code> / <code class="text-[var(--accent)]">.lyricsfile.yaml</code>)</h2>
      <span class="rounded-full bg-indigo-500/15 px-3 py-1 text-xs font-medium text-indigo-300">Beginner · 3 min</span>
    </div>
    <ol class="list-decimal space-y-2 pl-5 text-sm text-[var(--ink-secondary)]">
      <li>In the Hierarchy panel, click <strong class="text-[var(--ink)]">+ Add Layer → Visual Layers → Lyrics</strong>.</li>
      <li>In the Inspector under <strong class="text-[var(--ink)]">Lyrics Source &amp; Timing</strong>, click <strong class="text-[var(--ink)]">Import Lyrics...</strong> and choose a <code class="text-[var(--accent)]">.lrc</code>, Enhanced <code class="text-[var(--accent)]">.lrc</code>, or <code class="text-[var(--accent)]">.lyricsfile.yaml</code> file (it embeds directly into your <code class="text-[var(--accent)]">.iota</code> project).</li>
      <li>Pick an <strong class="text-[var(--ink)]">Animation Preset</strong>: try <code class="text-[var(--accent)]">KaraokeSweep</code> for a sub-pixel luminous fill sweep, or <code class="text-[var(--accent)]">AppleMusicFlow</code> for a spring-scrolling multi-line stack.</li>
      <li>Position the layer cleanly below your spectrum (e.g. <code class="text-[var(--accent)]">position = (0.5, 0.86)</code>), raise <code class="text-[var(--accent)]">activeHdrGain</code> to <code class="text-[var(--accent)]">1.4–1.6</code> so sung words catch bloom, and nudge <code class="text-[var(--accent)]">syncOffsetMs</code> if the vocals lead or lag.</li>
    </ol>
    <p class="text-xs text-[var(--ink-muted)]">
      Full format &amp; preset breakdown: <a href="{base}/docs/lyrics-and-text/" class="text-[var(--accent)] underline hover:text-[var(--accent)]">Lyrics &amp; Text Tokens</a>.
    </p>
  </section>

  <section class="space-y-4 rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-6">
    <div class="flex flex-wrap items-center justify-between gap-2">
      <h2 class="text-xl font-semibold text-[var(--ink)]">3. Drive Shaders &amp; Intro Typing with the Lua Live Hook</h2>
      <span class="rounded-full bg-emerald-500/15 px-3 py-1 text-xs font-medium text-emerald-300">Intermediate · 5 min</span>
    </div>
    <p class="text-sm text-[var(--ink-secondary)]">
      Open <strong class="text-[var(--ink)]">Script Editor → Live Shader Hook</strong>, paste the script below, and click
      <strong class="text-[var(--ink)]">Enable</strong>. It runs deterministically in both real-time preview and offline FFmpeg export:
    </p>
    <pre class="overflow-x-auto rounded-lg bg-[var(--bg-elevated)] p-4 text-xs text-[var(--ink)]"><code>{luaProgressHook}</code></pre>
    <p class="text-xs text-[var(--ink-muted)]">
      Then declare <code class="text-[var(--accent)]">uniform float u_trackProgress;</code> inside any
      <a href="{base}/docs/shaders/" class="text-[var(--accent)] underline hover:text-[var(--accent)]">Custom GLSL Shader</a>
      to animate orbital progress rings, outro fades, or lyric-reactive atmospheres automatically for any track length.
    </p>
  </section>
</DocsShell>
