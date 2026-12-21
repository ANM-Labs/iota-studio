<script lang="ts">
	import { base } from '$app/paths';
	import { ArrowUpRight } from 'lucide-svelte';
	import DocsShell from '$lib/components/DocsShell.svelte';
	import Seo from '$lib/components/Seo.svelte';
	import { DOCS_NAV, SITE } from '$lib/data/site';
</script>

<Seo
	title="Documentation - {SITE.name}"
	description="Complete reference for Iota Studio: Timeline & Keyframes, 20 Elements, 26 MVars, GLSL 450 Shaders, Lua 5.4 Scripting, MCP Bridge, and Linux/Wayland."
/>

<DocsShell>
	<div class="eyebrow eyebrow-accent mb-2">Documentation</div>
	<h1>Getting Started with Iota Studio</h1>
	<p>
		Learn the workspace layout, project serialization formats, cross-platform audio linking, and editing shortcuts.
	</p>

	<div class="not-prose my-6 grid gap-3 sm:grid-cols-2">
		{#each DOCS_NAV.slice(1) as item}
			<a
				href="{base}{item.href}"
				class="group rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-4 no-underline transition-colors hover:border-[var(--accent-border)]"
			>
				<div class="flex items-center justify-between gap-2">
					<span class="font-[var(--font-display)] text-sm font-semibold text-[var(--ink)] group-hover:text-[var(--accent)]">
						{item.title}
					</span>
					<ArrowUpRight size={13} class="shrink-0 text-[var(--ink-muted)] group-hover:text-[var(--accent)]" />
				</div>
				<p class="mt-1.5 text-xs leading-relaxed text-[var(--ink-secondary)]">{item.summary}</p>
			</a>
		{/each}
	</div>

	<h2>Project Formats &amp; Portability</h2>
	<div class="not-prose grid gap-3 sm:grid-cols-3 text-xs">
		<div class="rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-4">
			<code class="font-[var(--font-mono)] font-semibold text-[var(--accent)]">.iota</code>
			<p class="mt-1.5 leading-relaxed text-[var(--ink-secondary)]">
				Native zipped Iota Studio project bundle containing <code>scene.json</code> plus all <code>local:</code> textures, fonts, and GLSL shaders.
			</p>
		</div>
		<div class="rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-4">
			<code class="font-[var(--font-mono)] font-semibold text-[var(--warm)]">.viz</code>
			<p class="mt-1.5 leading-relaxed text-[var(--ink-secondary)]">
				Avee Player preset import/export archive. Always keep a backup of original mobile <code>.viz</code> files before overwriting.
			</p>
		</div>
		<div class="rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-4">
			<code class="font-[var(--font-mono)] font-semibold text-[var(--secondary)]">.json</code>
			<p class="mt-1.5 leading-relaxed text-[var(--ink-secondary)]">
				Human-readable uncompressed scene JSON ideal for version control, diffing, or programmatic editing.
			</p>
		</div>
	</div>

	<h2>Quick Start Workflow</h2>
	<ol>
		<li>Open a starter template from the <a href="{base}/templates/">Templates</a> gallery or launch <a href="{base}/studio/">Web Studio</a>.</li>
		<li>Drop an audio file (<code>.mp3</code>, <code>.wav</code>, <code>.flac</code>, <code>.ogg</code>, <code>.m4a</code>, <code>.opus</code>) into the workspace.</li>
		<li>Add or tune layers in the Timeline &amp; Inspector, bind properties to <strong>SoundKeys (R1/R2/R3)</strong> or <strong>MVars</strong>, and keyframe parameters in the Graph Editor.</li>
		<li>Export high-framerate video with hardware FFmpeg acceleration on desktop (NVENC / AMF / QSV / VA-API).</li>
	</ol>
</DocsShell>
