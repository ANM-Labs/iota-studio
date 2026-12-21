<script lang="ts">
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';
	import { ELEMENTS, MVAR_MODES } from '$lib/data/site';
</script>

<Seo title="Elements & Audio-Reactive MVars — Iota Studio Docs" />

<DocsShell>
<header>
    <div class="font-mono text-xs uppercase tracking-wider text-[var(--accent)]">Reference</div>
    <h1 class="mt-2 text-3xl font-bold text-[var(--ink)]">Elements, SoundKeys &amp; MVar Modes</h1>
    <p class="mt-2 text-sm leading-relaxed text-[var(--ink-secondary)]">
      Every layer property marked as an <code class="font-mono text-[var(--accent)]">MVar</code> can combine multiple audio-reactive slots driven by beat, spectrum bands, time, and harmonic shake generators.
    </p>
  </header>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">Scene Element Types ({ELEMENTS.length})</h2>
    <div class="divide-y divide-[var(--border)] rounded-xl border border-[var(--border)] bg-[#0d121c]">
      {#each ELEMENTS as el}
          <div class="flex flex-col gap-1 px-4 py-3 sm:flex-row sm:items-center sm:justify-between">
            <div>
              <code class="font-mono text-sm font-semibold text-[var(--accent)]">{el.name}</code>
              <p class="mt-0.5 text-xs text-[var(--ink-secondary)]">{el.summary}</p>
            </div>
            <span class="self-start rounded border border-[var(--border-strong)] bg-slate-800/80 px-2 py-0.5 text-[10px] font-medium uppercase text-[var(--ink-secondary)] sm:self-center">
              {el.category}
            </span>
          </div>
        {/each}
    </div>
  </section>

  <section class="space-y-3">
    <h2 class="text-xl font-semibold text-[var(--ink)]">All {MVAR_MODES.length} MVar Signal Modes</h2>
    <p class="text-xs leading-relaxed text-[var(--ink-secondary)]">
      Available in Inspector MVar pickers and serialized directly inside <code class="font-mono">.iota</code> / <code class="font-mono">.viz</code> scenes.
    </p>
    <div class="grid gap-2 sm:grid-cols-2 md:grid-cols-3">
      {#each MVAR_MODES as mode}
          <div class="rounded-lg border border-[var(--border)] bg-[#0d121c] px-3 py-2 font-mono text-xs text-[var(--accent)]">
            {mode}
          </div>
        {/each}
    </div>
  </section>
</DocsShell>
