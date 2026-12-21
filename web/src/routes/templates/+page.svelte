<script lang="ts">
	import { base } from '$app/paths';
	import { onMount } from 'svelte';
	import { ArrowUpRight, Download, Play, Search } from 'lucide-svelte';
	import Seo from '$lib/components/Seo.svelte';
	import { SITE } from '$lib/data/site';

	interface TemplateItem {
		id: string;
		title: string;
		summary: string;
		authorName: string;
		authorUrl: string;
		category: string;
		tags: string[];
		featured: boolean;
		hasCustomShaders: boolean;
		width: number;
		height: number;
		fps: number;
		previewUrl: string;
		archiveUrl: string;
		openParam: string;
	}

	const categories = ['All', 'Shader Showcase', 'Spectrum', 'Particles', 'Minimal', 'HUD & Telemetry', 'Starter'];

	let items = $state<TemplateItem[]>([]);
	let loading = $state(true);
	let usingFallback = $state(false);
	let search = $state('');
	let activeCategory = $state('All');

	function normalizeCatalog(data: { templates?: Array<Record<string, unknown>> }): TemplateItem[] {
		const list = Array.isArray(data?.templates) ? data.templates : [];
		const prefix = `${base}/studio/templates/`;
		return list
			.map((item) => {
				const file = typeof item.file === 'string' ? item.file : '';
				const isFallback = !item.archiveUrl && Boolean(file);
				const archiveUrl = typeof item.archiveUrl === 'string' ? item.archiveUrl : isFallback ? `${prefix}${file}` : '';
				const openParam = isFallback ? `templates/${file}` : archiveUrl;
				const author = (item.author ?? {}) as { name?: string; url?: string };
				return {
					id: String(item.id || ''),
					title: String(item.title || item.id || 'Untitled'),
					summary: String(item.summary || item.description || ''),
					authorName: String(author.name || 'Iota Studio'),
					authorUrl: String(author.url || ''),
					category: String(item.category || 'Spectrum'),
					tags: Array.isArray(item.tags) ? item.tags.map(String) : [],
					featured: Boolean(item.featured || isFallback),
					hasCustomShaders: Boolean(item.hasCustomShaders),
					width: Number(item.width || 1920),
					height: Number(item.height || 1080),
					fps: Number(item.fps || 60),
					previewUrl: item.previewUrl ? String(item.previewUrl) : '',
					archiveUrl,
					openParam
				};
			})
			.filter((x) => Boolean(x.archiveUrl));
	}

	onMount(async () => {
		try {
			const res = await fetch(SITE.templatesCatalogUrl);
			if (!res.ok) throw new Error('Catalog fetch failed');
			const data = await res.json();
			items = normalizeCatalog(data);
		} catch {
			usingFallback = true;
			try {
				const res = await fetch(`${base}/studio/templates/manifest.json`);
				if (res.ok) {
					const data = await res.json();
					items = normalizeCatalog(data);
				}
			} catch {
				items = [];
			}
		} finally {
			loading = false;
		}
	});

	const filtered = $derived(
		items.filter((item) => {
			if (activeCategory !== 'All' && item.category !== activeCategory) return false;
			const q = search.trim().toLowerCase();
			if (!q) return true;
			return `${item.title} ${item.summary} ${item.authorName} ${item.tags.join(' ')}`
				.toLowerCase()
				.includes(q);
		})
	);
</script>

<Seo
	title="Templates — {SITE.name}"
	description="Browse community and starter .iota visualizer templates for desktop or launch straight in Web Studio."
/>

<div class="space-y-6">
	<header class="swiss-frame rounded-xl p-6 sm:p-8">
		<div class="flex flex-wrap items-end justify-between gap-4">
			<div>
				<span class="eyebrow eyebrow-accent">00 / Community &amp; Starters</span>
				<h1 class="mt-2 font-[var(--font-display)] text-4xl font-bold tracking-tight text-[var(--ink)] sm:text-5xl">
					Visualizer Templates<span class="text-[var(--accent)]">.</span>
				</h1>
				<p class="mt-3 max-w-2xl text-sm leading-relaxed text-[var(--ink-secondary)] sm:text-base">
					Visual-only <code>.iota</code> templates from <a href={SITE.templatesRepoUrl} target="_blank" rel="noopener noreferrer" class="text-[var(--accent)] hover:underline">iota-studio-templates</a>.
				</p>
			</div>
			<div class="flex flex-wrap gap-2.5">
				<a
					href={`${SITE.templatesRepoUrl}/blob/main/CONTRIBUTING.md`}
					target="_blank"
					rel="noopener noreferrer"
					class="inline-flex items-center gap-1.5 rounded-lg bg-[var(--accent)] px-4 py-2 text-sm font-semibold text-[var(--accent-on)]"
				>
					Submit Template <ArrowUpRight size={14} />
				</a>
				<a
					href="{base}/studio/"
					class="inline-flex items-center gap-1.5 rounded-lg border border-[var(--border-strong)] bg-[var(--surface-solid)] px-4 py-2 text-sm font-medium text-[var(--ink)] hover:border-[var(--accent-border)]"
				>
					Open Web Studio
				</a>
			</div>
		</div>

		<div class="mt-6 flex flex-col gap-3 border-t border-[var(--border)] pt-5 sm:flex-row sm:items-center sm:justify-between">
			<div class="relative w-full sm:max-w-xs">
				<Search size={14} class="pointer-events-none absolute top-1/2 left-3 -translate-y-1/2 text-[var(--ink-muted)]" />
				<input
					bind:value={search}
					type="search"
					placeholder="Search by name, author, or tag..."
					class="w-full rounded-md border border-[var(--border)] bg-[var(--surface-solid)] py-1.5 pr-3 pl-9 text-sm text-[var(--ink)] placeholder:text-[var(--ink-muted)] focus:border-[var(--accent-border)] focus:outline-none"
				/>
			</div>
			<div class="flex flex-wrap gap-1.5">
				{#each categories as cat}
					<button
						type="button"
						onclick={() => (activeCategory = cat)}
						class="cursor-pointer rounded-md border px-2.5 py-1 font-[var(--font-mono)] text-[11px] transition-colors {activeCategory ===
						cat
							? 'border-[var(--accent-border)] bg-[var(--accent-soft)] text-[var(--accent)]'
							: 'border-[var(--border)] bg-[var(--surface-solid)] text-[var(--ink-muted)] hover:text-[var(--ink)]'}"
					>
						{cat}
					</button>
				{/each}
			</div>
		</div>
	</header>

	<div class="font-[var(--font-mono)] text-xs text-[var(--ink-muted)]">
		{#if loading}
			Loading catalog…
		{:else if usingFallback}
			<span class="text-[var(--warm)]">Showing bundled fallback templates ({filtered.length})</span>
		{:else}
			{filtered.length} template{filtered.length === 1 ? '' : 's'} shown
		{/if}
	</div>

	{#if !loading && filtered.length === 0}
		<div class="swiss-frame rounded-xl p-10 text-center font-[var(--font-mono)] text-xs text-[var(--ink-muted)]">
			No templates match your filters.
		</div>
	{:else}
		<div class="grid gap-4 sm:grid-cols-2 lg:grid-cols-3">
			{#each filtered as tpl}
				<article class="swiss-frame swiss-frame-hover flex flex-col justify-between gap-4 overflow-hidden rounded-xl p-5">
					<div>
						{#if tpl.previewUrl}
							<img
								src={tpl.previewUrl}
								alt={tpl.title}
								loading="lazy"
								class="mb-4 aspect-video w-full rounded-lg border border-[var(--border)] object-cover"
							/>
						{/if}
						<div class="flex items-center justify-between gap-2">
							<span class="mono-chip">{tpl.category}</span>
							<span class="font-[var(--font-mono)] text-[10px] text-[var(--ink-muted)] tabular">
								{tpl.width}×{tpl.height} · {tpl.fps}fps
							</span>
						</div>
						<h2 class="mt-3 font-[var(--font-display)] text-lg font-semibold text-[var(--ink)]">{tpl.title}</h2>
						<p class="mt-1.5 text-xs leading-relaxed text-[var(--ink-secondary)]">{tpl.summary}</p>
						<div class="mt-2 font-[var(--font-mono)] text-[11px] text-[var(--ink-muted)]">
							by {tpl.authorName}
							{#if tpl.hasCustomShaders}
								<span class="ml-1.5 text-[var(--accent)]">· GLSL</span>
							{/if}
						</div>
					</div>

					<div class="flex flex-wrap gap-2 border-t border-[var(--border)] pt-3">
						<a
							href={`${base}/studio/?template=${encodeURIComponent(tpl.openParam)}`}
							class="inline-flex flex-1 items-center justify-center gap-1.5 rounded-lg bg-[var(--accent)] px-3 py-2 text-xs font-semibold text-[var(--accent-on)]"
						>
							<Play size={12} />
							Open in Studio
						</a>
						<a
							href={tpl.archiveUrl}
							target="_blank"
							rel="noopener noreferrer"
							class="inline-flex items-center justify-center gap-1 rounded-lg border border-[var(--border-strong)] bg-[var(--surface-solid)] px-3 py-2 text-xs text-[var(--ink)] hover:border-[var(--accent-border)]"
						>
							<Download size={12} />
							.iota
						</a>
					</div>
				</article>
			{/each}
		</div>
	{/if}
</div>
