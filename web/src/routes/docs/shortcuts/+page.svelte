<script lang="ts">
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';

const groups = [
  {
    title: 'File, Edit & View',
    rows: [
      ['F1', 'Toggle Built-in Documentation panel'],
      ['F3', 'Toggle real-time Performance Overlay (FPS, timings, draw calls, memory)'],
      ['Ctrl + N', 'Open Project Manager modal'],
      ['Ctrl + O', 'Open Project / Preset (.iota / .viz / .json)'],
      ['Ctrl + S', 'Save current project (or apply active Shader Editor edits)'],
      ['Ctrl + Shift + S', 'Save Project As (.iota)'],
      ['Ctrl + Z', 'Undo last edit'],
      ['Ctrl + Y / Ctrl + Shift + Z', 'Redo undone edit'],
      ['Ctrl + Click (Slider)', 'Type an exact numeric value directly into any slider'],
    ],
  },
  {
    title: 'Playback, Navigation & Zoom',
    rows: [
      ['Space', 'Play / Pause audio playback'],
      ['Left / Right or PageUp / PageDown', 'Step backward / forward by 1 frame (+Shift: 10 frames)'],
      ['J / K', 'Jump playhead to Previous / Next keyframe across layers'],
      ['Ctrl + Wheel (Timeline)', 'Zoom Timeline horizontally around cursor'],
      ['Alt + Wheel (Graph Editor)', 'Zoom Graph Editor Y-axis'],
    ],
  },
  {
    title: 'Layers & Timeline Editing',
    rows: [
      ['Ctrl + C / Ctrl + X / Ctrl + V', 'Copy / Cut / Paste selected keyframes (or selected layers/comp)'],
      ['Ctrl + D', 'Duplicate selected layers or composition'],
      ['Ctrl + Shift + C', 'Pre-Compose selected layers into a nested composition'],
      ['Ctrl + Shift + D', 'Split selected layer(s) at the current playhead time'],
      ['Delete / Backspace', 'Delete selected keyframes (or selected layers/secondary comp)'],
      ['Ctrl + A', 'Select all layers (or all keyframes when in Graph Editor)'],
      ['Ctrl + Up / Down', 'Move selected layers up or down one slot'],
      ['Ctrl + Shift + Up / Down', 'Send selected layers to top or bottom of composition'],
      ['F2 / Double-Click', 'Rename selected layer or composition inline'],
      ['F4', 'Toggle Timeline Blend Modes / Switches (Lock, Shy) column'],
      ['B / N', 'Set Work Area Start / End to current playhead'],
      ['M', 'Add timeline marker at current playhead'],
      ['P / S / R / T', 'Reveal Position / Scale / Rotation / Opacity track in Timeline'],
      ['U', 'Toggle reveal of all animated properties on selected layers'],
      ['[ / ]', 'Move layer In-Point or Out-Point to current playhead'],
      ['Alt + [ / Alt + ]', 'Trim layer In-Point or Out-Point to current playhead'],
      ['Alt + Drag (Clip Bar)', 'Slip layer In/Out window without moving keyframes (plain Drag moves both)'],
    ],
  },
  {
    title: 'Keyframes & Graph Editor',
    rows: [
      ['F9', 'Apply Easy Ease (smooth In/Out) to selected keyframes'],
      ['Shift + F9', 'Apply Easy Ease In to selected keyframes'],
      ['Ctrl + Shift + F9', 'Apply Easy Ease Out to selected keyframes'],
      ['Ctrl + Shift + K', 'Open numeric Keyframe Velocity dialog (Speed & Influence %)'],
      ['Alt + Drag (End Key)', 'Proportionally time-stretch a multi-key selection'],
      ['Alt + Drag (Graph Handle)', 'Break Bezier tangent handles independently'],
      ['Shift + Drag (Graph Key/Handle)', 'Lock movement to Time (X) or Value/Speed (Y) axis'],
    ],
  },
];
</script>

<Seo title="Keyboard & Mouse Shortcuts" />

<DocsShell>
<div>
    <p class="text-xs font-semibold uppercase tracking-wider text-cyan-400">Start Here</p>
    <h1 class="mt-2 text-3xl font-bold tracking-tight text-[var(--ink)]">Studio Keyboard &amp; Mouse Shortcuts</h1>
    <p class="mt-3 text-[var(--ink-secondary)]">
      Full hotkey parity with the in-app <strong class="text-[var(--ink)]">F1 Documentation</strong> panel.
    </p>
  </div>

  {#each groups as group}
    <section class="space-y-3">
      <h2 class="text-xl font-semibold text-[var(--ink)]">{group.title}</h2>
      <div class="overflow-x-auto rounded-xl border border-[var(--border)]">
        <table class="w-full text-left text-sm">
          <thead class="bg-[var(--surface-solid)] text-xs uppercase text-[var(--ink-muted)]">
            <tr>
              <th class="w-2/5 px-4 py-3">Shortcut</th>
              <th class="px-4 py-3">Action</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-[var(--border)] bg-[var(--bg-elevated)]/40 text-[var(--ink-secondary)]">
            {#each group.rows as [keys, action]}
              <tr>
                <td class="px-4 py-2.5 font-mono text-xs text-[var(--accent)]">{keys}</td>
                <td class="px-4 py-2.5">{action}</td>
              </tr>
            {/each}
          </tbody>
        </table>
      </div>
    </section>
  {/each}
</DocsShell>
