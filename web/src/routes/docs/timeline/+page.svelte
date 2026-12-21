<script lang="ts">
	import { base } from '$app/paths';
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';

const easingModes = [
  ['Linear', 'Diamond', 'Constant rate of change between keyframes with sharp velocity corners.'],
  ['Easy Ease (F9)', 'Hourglass', 'Smooth cubic ease-in and ease-out on both sides of the keyframe.'],
  ['Ease In (Shift+F9)', 'Half-Right Diamond', 'Gradually decelerates into the keyframe.'],
  ['Ease Out (Ctrl+Shift+F9)', 'Half-Left Diamond', 'Gradually accelerates out of the keyframe.'],
  ['Hold / Step', 'Square', 'Holds the exact value until the next keyframe with an instant jump.'],
  ['Custom Bezier / Continuous', 'Circle', 'Editable cubic Bezier tangent handles with Auto, Continuous, or Broken slopes.'],
];
</script>

<Seo title="Timeline, Keyframes & Graph Editor" />

<DocsShell>
<div>
    <p class="text-xs font-semibold uppercase tracking-wider text-cyan-400">Start Here</p>
    <h1 class="mt-2 text-3xl font-bold tracking-tight text-[var(--ink)]">Timeline, Keyframes &amp; Graph Editor</h1>
    <p class="mt-3 text-[var(--ink-secondary)]">
      Iota Studio uses an After Effects / Premiere Pro style keyframe workflow across both the
      <strong class="text-[var(--ink)]">Inspector</strong> and the <strong class="text-[var(--ink)]">Audio &amp; Timeline</strong> panel,
      supporting Dope Sheet multi-key editing, clip trimming/fades, parent rigging, and a timeline-aligned
      Value &amp; Speed Graph Editor.
    </p>
  </div>

  <section class="space-y-4">
    <h2 class="text-xl font-semibold text-[var(--ink)]">1. Stopwatch, Live Values &amp; Separate Dimensions</h2>
    <div class="grid gap-4 sm:grid-cols-2">
      <div class="rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-5">
        <h3 class="text-sm font-semibold text-[var(--accent)]">Arming Keyframes</h3>
        <p class="mt-2 text-sm text-[var(--ink-secondary)]">
          Click the circular <strong class="text-[var(--ink)]">Stopwatch</strong> button next to any animatable property
          (Transform, Opacity, Blur, Glow, Text Typewriter Reveal, or Shader <code class="text-[var(--accent)]">@param</code>)
          to enable animation and drop the first keyframe at the playhead.
        </p>
      </div>
      <div class="rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-5">
        <h3 class="text-sm font-semibold text-[var(--accent)]">Live Evaluated Cyan Fields</h3>
        <p class="mt-2 text-sm text-[var(--ink-secondary)]">
          Armed controls display live evaluated values in cyan and automatically update or insert a keyframe when edited - preserving
          existing easing when modifying an existing key. Use <code class="text-[var(--accent)]">&lt; ◆ &gt;</code> to jump between keys or toggle at the playhead.
        </p>
      </div>
      <div class="rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-5">
        <h3 class="text-sm font-semibold text-[var(--accent)]">Separate Dimensions</h3>
        <p class="mt-2 text-sm text-[var(--ink-secondary)]">
          Click <strong class="text-[var(--ink)]">Sep</strong> on <code class="text-[var(--accent)]">position</code> or
          <code class="text-[var(--accent)]">scale</code> to split into independent X and Y tracks
          (<code class="text-[var(--accent)]">position.x</code>, <code class="text-[var(--accent)]">position.y</code>) for curved arcs and
          asymmetric easing. Click <strong class="text-[var(--ink)]">Join</strong> to merge back.
        </p>
      </div>
      <div class="rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-5">
        <h3 class="text-sm font-semibold text-[var(--accent)]">Sub-Composition Local Time</h3>
        <p class="mt-2 text-sm text-[var(--ink-secondary)]">
          Nested compositions expose <code class="text-[var(--accent)]">startOffsetSec</code> and
          <code class="text-[var(--accent)]">durationSec</code>, keeping sub-comp keyframes and trim handles perfectly synced
          when referenced from Composition 0.
        </p>
      </div>
    </div>
  </section>

  <section class="space-y-4">
    <h2 class="text-xl font-semibold text-[var(--ink)]">2. Layers, Clip Trimming &amp; Context Menu</h2>
    <ul class="space-y-2.5 rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-5 text-sm text-[var(--ink-secondary)]">
      <li><strong class="text-[var(--ink)]">Layer Twirl-Down (&gt;):</strong> Expand any layer for inline Transform scrubbers, active animated tracks, and a <strong class="text-[var(--ink)]">+ Property...</strong> picker to expose any property or shader <code class="text-[var(--accent)]">@param</code> directly in the Timeline.</li>
      <li><strong class="text-[var(--ink)]">Unified Context Menu:</strong> Right-click either a layer header or its clip bar for Rename (<code class="text-[var(--accent)]">F2</code>), Solo / Mute / Lock, Duplicate, Split at Playhead (<code class="text-[var(--accent)]">Ctrl+Shift+D</code>), Trim/Align In/Out, Pre-Compose (<code class="text-[var(--accent)]">Ctrl+Shift+C</code>), and Keyframe actions.</li>
      <li><strong class="text-[var(--ink)]">Trimming, Fades &amp; Slipping:</strong> Drag left/right clip edges for In/Out points, drag top-corner handles for smooth Fade In / Fade Out, <code class="text-[var(--accent)]">Alt+Drag</code> the clip body to slip In/Out without moving keyframes (plain drag moves both together), and drag layer headers vertically to reorder.</li>
      <li><strong class="text-[var(--ink)]">Work Area &amp; Markers:</strong> Press <code class="text-[var(--accent)]">B</code> / <code class="text-[var(--accent)]">N</code> to set Work Area bounds for looping or partial FFmpeg export, and <code class="text-[var(--accent)]">M</code> to drop named section markers accessible from Lua scripts.</li>
      <li><strong class="text-[var(--ink)]">Timecode &amp; Snapping:</strong> Switch ruler units between SMPTE (<code class="text-[var(--accent)]">HH:MM:SS:FF</code>), Seconds, and Frames, and toggle Snap to align edits onto frame ticks, playhead, or neighboring keyframes.</li>
    </ul>
  </section>

  <section class="space-y-4">
    <h2 class="text-xl font-semibold text-[var(--ink)]">3. Dope Sheet Multi-Key Editing &amp; Easing</h2>
    <p class="text-sm text-[var(--ink-secondary)]">
      Marquee-drag across empty keyframe space to box-select keys across tracks, or <code class="text-[var(--accent)]">Ctrl+Click</code>
      individual keys. Hold <code class="text-[var(--accent)]">Alt</code> while dragging the first or last key of a multi-key selection to
      proportionally time-stretch the entire animation.
    </p>
    <div class="overflow-x-auto rounded-xl border border-[var(--border)]">
      <table class="w-full text-left text-sm">
        <thead class="bg-[var(--surface-solid)] text-xs uppercase text-[var(--ink-muted)]">
          <tr>
            <th class="px-4 py-3">Easing Mode</th>
            <th class="px-4 py-3">Key Icon</th>
            <th class="px-4 py-3">Behavior</th>
          </tr>
        </thead>
        <tbody class="divide-y divide-[var(--border)] bg-[var(--bg-elevated)]/40 text-[var(--ink-secondary)]">
          {#each easingModes as [name, icon, desc]}
            <tr>
              <td class="px-4 py-2.5 font-medium text-[var(--ink)]">{name}</td>
              <td class="px-4 py-2.5 font-mono text-xs text-[var(--accent)]">{icon}</td>
              <td class="px-4 py-2.5">{desc}</td>
            </tr>
          {/each}
        </tbody>
      </table>
    </div>
  </section>

  <section class="space-y-4">
    <h2 class="text-xl font-semibold text-[var(--ink)]">4. Value &amp; Speed Graph Editor</h2>
    <div class="rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] p-5 text-sm text-[var(--ink-secondary)] space-y-3">
      <p>
        Click <strong class="text-[var(--ink)]">Graph</strong> in the Timeline toolbar to switch between Dope Sheet and the
        timeline-aligned Curve Graph Editor:
      </p>
      <ul class="list-disc pl-5 space-y-1.5">
        <li><strong class="text-[var(--ink)]">Value Graph vs. Speed Graph:</strong> Value mode plots exact numeric values (Y) over time (X) with draggable cubic Bezier handles; Speed mode plots rate-of-change (units/sec) with horizontal influence handles and vertical speed drag.</li>
        <li><strong class="text-[var(--ink)]">Tangent Modes &amp; Modifiers:</strong> Supports <strong class="text-[var(--ink)]">Auto</strong> (C1 smooth), <strong class="text-[var(--ink)]">Continuous</strong> (locked slope, independent handle lengths), and <strong class="text-[var(--ink)]">Broken</strong> (corner handles). <code class="text-[var(--accent)]">Alt+Drag</code> any tangent handle to break it; <code class="text-[var(--accent)]">Shift+Drag</code> to lock X or Y axis; <code class="text-[var(--accent)]">Alt+Wheel</code> to zoom the Y-axis.</li>
        <li><strong class="text-[var(--ink)]">Numeric Keyframe Velocity:</strong> Press <code class="text-[var(--accent)]">Ctrl+Shift+K</code> (or right-click keys → <em>Keyframe Velocity...</em>) to enter exact Incoming/Outgoing Speed and Influence % (<code class="text-[var(--accent)]">0.01..100%</code>).</li>
      </ul>
      <p class="pt-1 text-xs text-[var(--ink-muted)]">
        See <a href="{base}/docs/shortcuts/" class="text-[var(--accent)] underline hover:text-[var(--accent)]">Keyboard Shortcuts</a> for the complete list of Timeline &amp; Graph Editor hotkeys.
      </p>
    </div>
  </section>
</DocsShell>
