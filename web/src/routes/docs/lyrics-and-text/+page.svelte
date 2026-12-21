<script lang="ts">
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';

const presets = [
  ['CinemaFade', 'SingleLine', 'SlideUp + Fade', 'ColorShift', 'Soft ease-out upward drift with airy tracking for clean editorial subtitles.'],
  ['AppleMusicFlow', 'AppleMusicScroll', 'SlideUp (Spring)', 'HdrGlow', 'Spring-scrolling vertical stack (2 before / 3 after) with active scale & luminous HDR lift.'],
  ['KaraokeSweep', 'DualLine', 'Fade', 'KaraokeSweep', 'Sub-pixel left-to-right GPU fill sweep synced to ELRC/YAML word timings or line duration.'],
  ['KineticSlide', 'SingleLine', 'SlideLeft / SlideRight', 'ColorShift', 'Snappy horizontal whip-slide with elastic overshoot on enter and crisp exit.'],
  ['BlurDissolve', 'SingleLine', 'ExpandTracking', 'HdrGlow', 'Ethereal letter-tracking expansion and scale-breathe dissolve for atmospheric visuals.'],
  ['Typewriter', 'SingleLine', 'Typewriter + Cursor', 'None', 'True UTF-8 codepoint-safe character typing with blinking Bar (|) cursor.'],
  ['WordPopBeat', 'SingleLine', 'WordPop + ScaleShrink', 'WordPop', 'Per-word scale bounce & HDR glow burst synced to word timings and audio beat punch.'],
  ['GlitchSnap', 'SingleLine', 'GlitchSnap', 'HdrGlow', 'High-energy horizontal jitter snap-in and snap-out tuned for drops.'],
];

const tokens = [
  ['{ArtistAndTitle}', "Track artist and title formatted as 'Artist - Title' (falls back to title if artist is empty)."],
  ['{MarkedArtistAndTitle}', "Two-line label: 'Iota Studio' above 'Artist - Title'."],
  ['{ArtistOrTitle}', 'Displays Artist if present in track metadata, otherwise falls back to Title.'],
  ['{Artist}', 'Track artist tag extracted from audio metadata (ID3 / Vorbis / FFprobe).'],
  ['{Title}', 'Track title tag (or filename stem fallback).'],
  ['{Album}', 'Album name tag from audio metadata.'],
  ['{TimeCurrent}', 'Current playback timestamp formatted as MM:SS.'],
  ['{TimeRemaining}', 'Remaining track duration formatted as -MM:SS.'],
  ['{TimeLength}', 'Total loaded audio track length formatted as MM:SS.'],
  ['{Fps}', 'Live Studio viewport or fixed export frame rate.'],
  ['{FrameTime}', "Last rendered frame time in milliseconds (e.g. '4.2 ms')."],
  ['{StatFlush}', "Last frame's GPU draw call count."],
  ['{RTSwitch}', 'Render target switch count during the last frame.'],
];

const uris = [
  ['composition:0', 'Samples everything rendered beneath the current layer inside the same composition (adjustment layer capture).'],
  ['composition:1', 'Samples the offscreen render target produced by Composition 1 (use composition:2, composition:3, etc. for other comps).'],
  ['local:<filename>', 'References an image, .lrc / .lyricsfile.yaml file, GLSL shader (.glsl/.frag/.vert), video clip, audio track, or custom font embedded inside the .iota archive.'],
  ['internalres:white / black / transparent', 'Built-in solid 1x1 procedural textures.'],
  ['internalres:vignette80 / rainbow128', 'Built-in radial vignette mask and smooth 128-step horizontal rainbow ramp.'],
  ['internalres:particle_blur01 / particle_circle_blur4 / lens_flare', 'Built-in soft particle glow discs and procedural lens flare textures.'],
  ['internalres:placeholderart5', 'Default procedurally generated album cover placeholder texture.'],
];

const lrcExample = `[ti:Silver Eclipse]
[ar:ANM]
[offset:0]
[00:12.00]<00:12.00>We <00:12.45>rise <00:13.10>into <00:13.60>the <00:14.00>night
[00:18.20]星が降る夜
[00:18.20]A night of falling stars`;

const yamlExample = `version: "1.0"
metadata:
  title: "GIRLS"
  artist: "K/DA"
  offset_ms: 0
lines:
  - text: "Girls will be girls, yeah, we do what we want"
    start_ms: 7840
    end_ms: 11200
    words:
      - text: "Girls "
        start_ms: 7840
        end_ms: 8320
      - text: "will "
        start_ms: 8320
        end_ms: 8580`;
</script>

<Seo title="Lyrics (.lrc / .lyricsfile.yaml), Text Tokens & URIs" />

<DocsShell>
<div>
    <p class="text-xs font-semibold uppercase tracking-wider text-cyan-400">Core Reference</p>
    <h1 class="mt-2 text-3xl font-bold tracking-tight text-[var(--ink)]">Lyrics, Text Tokens &amp; Resource URIs</h1>
    <p class="mt-3 text-[var(--ink-secondary)]">
      Iota Studio renders Unicode, CJK, and RTL typography via Windows DirectWrite / Linux FreeType+HarfBuzz into a
      dynamic 2048×2048 GPU glyph atlas - powering both live metadata <strong class="text-[var(--ink)]">Text</strong> layers and
      the dedicated synced <strong class="text-[var(--ink)]">Lyrics</strong> layer.
    </p>
  </div>

  <section class="space-y-4">
    <h2 class="text-xl font-semibold text-[var(--ink)]">1. Synced Lyrics Layer (<code class="text-[var(--accent)]">Lyrics</code>)</h2>
    <p class="text-sm text-[var(--ink-secondary)]">
      Add a <strong class="text-[var(--ink)]">Lyrics</strong> layer from the Hierarchy panel, click
      <strong class="text-[var(--ink)]">Import Lyrics...</strong> (or drag a file from the Asset Browser), and pick an
      <strong class="text-[var(--ink)]">Animation Preset</strong>. The parser automatically detects all three formats:
    </p>
    <div class="grid gap-4 lg:grid-cols-2">
      <div class="rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-4">
        <div class="text-xs font-semibold uppercase tracking-wider text-[var(--accent)]">Standard &amp; Enhanced LRC (.lrc)</div>
        <p class="mt-1 text-xs text-[var(--ink-muted)]">
          Supports <code class="text-[var(--ink)]">[mm:ss.xx]</code>, repeated chorus timestamps, <code class="text-[var(--ink)]">[offset:]</code>,
          inline <code class="text-[var(--ink)]">&lt;mm:ss.xx&gt;</code> word karaoke, and same-timestamp dual-line translations.
        </p>
        <pre class="mt-3 overflow-x-auto rounded-lg bg-[var(--bg-elevated)] p-3 text-xs text-[var(--ink)]"><code>{lrcExample}</code></pre>
      </div>
      <div class="rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-4">
        <div class="text-xs font-semibold uppercase tracking-wider text-[var(--accent)]">Lyricsfile YAML (.lyricsfile.yaml v1.0)</div>
        <p class="mt-1 text-xs text-[var(--ink-muted)]">
          Native support for <code class="text-[var(--ink)]">metadata</code>, exact <code class="text-[var(--ink)]">start_ms</code> /
          <code class="text-[var(--ink)]">end_ms</code>, word-level <code class="text-[var(--ink)]">words[]</code>, and
          <code class="text-[var(--ink)]">instrumental: true</code>.
        </p>
        <pre class="mt-3 overflow-x-auto rounded-lg bg-[var(--bg-elevated)] p-3 text-xs text-[var(--ink)]"><code>{yamlExample}</code></pre>
      </div>
    </div>

    <h3 class="pt-2 text-base font-semibold text-[var(--ink)]">8 Built-In Animation Presets</h3>
    <div class="overflow-x-auto rounded-xl border border-[var(--border)]">
      <table class="w-full text-left text-sm">
        <thead class="bg-[var(--surface-solid)] text-xs uppercase text-[var(--ink-muted)]">
          <tr>
            <th class="px-4 py-3">Preset</th>
            <th class="px-4 py-3">Layout</th>
            <th class="px-4 py-3">Motion</th>
            <th class="px-4 py-3">Highlight</th>
            <th class="px-4 py-3">Style</th>
          </tr>
        </thead>
        <tbody class="divide-y divide-[var(--border)] bg-[var(--bg-elevated)]/40 text-[var(--ink-secondary)]">
          {#each presets as [name, layout, motion, hl, desc]}
            <tr>
              <td class="px-4 py-2.5 font-mono text-xs font-semibold text-[var(--accent)]">{name}</td>
              <td class="px-4 py-2.5 text-xs text-[var(--ink)]">{layout}</td>
              <td class="px-4 py-2.5 text-xs text-[var(--ink-secondary)]">{motion}</td>
              <td class="px-4 py-2.5 text-xs text-indigo-300">{hl}</td>
              <td class="px-4 py-2.5 text-xs">{desc}</td>
            </tr>
          {/each}
        </tbody>
      </table>
    </div>
    <p class="text-xs text-[var(--ink-muted)]">
      Every preset is a starting point - you can freely mix any <code class="text-[var(--ink)]">enterStyle</code>,
      <code class="text-[var(--ink)]">exitStyle</code>, <code class="text-[var(--ink)]">layoutMode</code>,
      <code class="text-[var(--ink)]">motionEasing</code>, and <code class="text-[var(--ink)]">syncOffsetMs</code> afterward.
    </p>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">2. Native Text Typewriter Reveal</h2>
    <div class="rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-5 text-sm text-[var(--ink-secondary)]">
      Every <strong class="text-[var(--ink)]">Text</strong> layer includes two built-in Typography properties:
      <code class="text-[var(--accent)]">typewriterReveal</code> (<code class="text-[var(--ink)]">0.0..1.0</code>, natively keyframeable)
      and <code class="text-[var(--accent)]">typewriterCursor</code> (<code class="text-[var(--ink)]">None</code>, <code class="text-[var(--ink)]">Bar |</code>,
      <code class="text-[var(--ink)]">Underscore _</code>, <code class="text-[var(--ink)]">Block ▌</code>). Slicing runs strictly on
      UTF-8 codepoint boundaries after live token expansion - so Japanese, Korean, and emoji characters are never clipped mid-glyph.
    </div>
  </section>

  <section class="space-y-4">
    <h2 class="text-xl font-semibold text-[var(--ink)]">3. Dynamic Text Tokens</h2>
    <div class="overflow-x-auto rounded-xl border border-[var(--border)]">
      <table class="w-full text-left text-sm">
        <thead class="bg-[var(--surface-solid)] text-xs uppercase text-[var(--ink-muted)]">
          <tr>
            <th class="px-4 py-3">Token</th>
            <th class="px-4 py-3">Output</th>
          </tr>
        </thead>
        <tbody class="divide-y divide-[var(--border)] bg-[var(--bg-elevated)]/40 text-[var(--ink-secondary)]">
          {#each tokens as [tok, desc]}
            <tr>
              <td class="px-4 py-2.5 font-mono text-xs text-[var(--accent)]">{tok}</td>
              <td class="px-4 py-2.5">{desc}</td>
            </tr>
          {/each}
        </tbody>
      </table>
    </div>
  </section>

  <section class="space-y-4">
    <h2 class="text-xl font-semibold text-[var(--ink)]">4. Resource URIs</h2>
    <div class="overflow-x-auto rounded-xl border border-[var(--border)]">
      <table class="w-full text-left text-sm">
        <thead class="bg-[var(--surface-solid)] text-xs uppercase text-[var(--ink-muted)]">
          <tr>
            <th class="px-4 py-3">URI Pattern</th>
            <th class="px-4 py-3">Meaning</th>
          </tr>
        </thead>
        <tbody class="divide-y divide-[var(--border)] bg-[var(--bg-elevated)]/40 text-[var(--ink-secondary)]">
          {#each uris as [uri, desc]}
            <tr>
              <td class="px-4 py-2.5 font-mono text-xs text-indigo-300">{uri}</td>
              <td class="px-4 py-2.5">{desc}</td>
            </tr>
          {/each}
        </tbody>
      </table>
    </div>
  </section>
</DocsShell>
