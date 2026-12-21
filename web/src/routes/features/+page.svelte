<script lang="ts">
	import { base } from '$app/paths';
	import { page } from '$app/state';
	import { Search } from 'lucide-svelte';
	import Seo from '$lib/components/Seo.svelte';
	import { BUILTIN_SHADERS, ELEMENTS, MVAR_MODES, SITE } from '$lib/data/site';

	let elementCategory = $state<'All' | 'Audio' | 'Visual' | 'Effect'>('All');
	let search = $state('');
	let shaderCategory = $state<string>('All');

	$effect(() => {
		const q = page.url.searchParams.get('q');
		if (q && !search) search = q;
	});

	const shaderCategories = ['All', ...Array.from(new Set(BUILTIN_SHADERS.map((s) => s.category)))];

	const filteredElements = $derived(
		ELEMENTS.filter((el) => {
			if (elementCategory !== 'All' && el.category !== elementCategory) return false;
			const q = search.trim().toLowerCase();
			if (!q) return true;
			return `${el.name} ${el.category} ${el.summary}`.toLowerCase().includes(q);
		})
	);

	const filteredShaders = $derived(
		BUILTIN_SHADERS.filter((s) => shaderCategory === 'All' || s.category === shaderCategory)
	);
</script>

<Seo
	title="Features — {SITE.name}"
	description="Explore all 20 visualizer layer types, 26 MVar audio-reactive signal modes, and 15 built-in GLSL 450 shaders."
/>

<div class="space-y-6">
	<header class="swiss-frame rounded-xl p-6 sm:p-8">
		<span class="eyebrow eyebrow-accent">00 / Features</span>
		<h1 class="mt-2 font-[var(--font-display)] text-4xl font-bold tracking-tight text-[var(--ink)] sm:text-5xl">
			Engine capabilities<span class="text-[var(--accent)]">.</span>
		</h1>
		<p class="mt-3 max-w-2xl text-sm leading-relaxed text-[var(--ink-secondary)] sm:text-base">
			Every layer, modulation mode, and shader bundled with Iota Studio across Windows, Linux, Android, and WebAssembly.
		</p>
	</header>

	<!-- 20 Elements Catalog -->
	<section class="swiss-frame overflow-hidden rounded-xl" id="elements">
		<div class="flex flex-col gap-4 border-b border-[var(--border)] p-5 sm:p-6">
			<div class="flex flex-wrap items-center justify-between gap-3">
				<span class="eyebrow">01 / Layer Types · {filteredElements.length} of {ELEMENTS.length}</span>
				<a href="{base}/docs/elements/" class="font-[var(--font-mono)] text-[11px] text-[var(--accent)] hover:underline">
					Full reference →
				</a>
			</div>

			<div class="flex flex-col gap-3 sm:flex-row sm:items-center sm:justify-between">
				<div class="relative w-full sm:max-w-xs">
					<Search size={14} class="pointer-events-none absolute top-1/2 left-3 -translate-y-1/2 text-[var(--ink-muted)]" />
					<input
						bind:value={search}
						type="search"
						placeholder="Filter elements..."
						class="w-full rounded-md border border-[var(--border)] bg-[var(--surface-solid)] py-1.5 pr-3 pl-9 text-sm text-[var(--ink)] placeholder:text-[var(--ink-muted)] focus:border-[var(--accent-border)] focus:outline-none"
					/>
				</div>
				<div class="flex flex-wrap gap-1.5">
					{#each ['All', 'Audio', 'Visual', 'Effect'] as cat}
						<button
							type="button"
							onclick={() => (elementCategory = cat as typeof elementCategory)}
							class="cursor-pointer rounded-md border px-2.5 py-1 font-[var(--font-mono)] text-[11px] transition-colors {elementCategory ===
							cat
								? 'border-[var(--accent-border)] bg-[var(--accent-soft)] text-[var(--accent)]'
								: 'border-[var(--border)] bg-[var(--surface-solid)] text-[var(--ink-muted)] hover:text-[var(--ink)]'}"
						>
							{cat}
						</button>
					{/each}
				</div>
			</div>
		</div>

		<div class="grid divide-y divide-[var(--border)] sm:grid-cols-2 sm:divide-y-0 lg:grid-cols-3">
			{#each filteredElements as el}
				<div class="border-b border-[var(--border)] p-5 sm:odd:border-r lg:border-r">
					<div class="flex items-center justify-between gap-2">
						<h2 class="font-[var(--font-mono)] text-sm font-semibold text-[var(--ink)]">{el.name}</h2>
						<span class="mono-chip">{el.category}</span>
					</div>
					<p class="mt-2 text-xs leading-relaxed text-[var(--ink-secondary)]">{el.summary}</p>
				</div>
			{/each}
		</div>
	</section>

	<!-- 26 MVar Modes -->
	<section class="swiss-frame rounded-xl p-5 sm:p-6" id="mvars">
		<div class="mb-4 flex items-center justify-between border-b border-[var(--border)] pb-3">
			<span class="eyebrow">02 / MVar Signal Modes · {MVAR_MODES.length} total</span>
		</div>
		<div class="flex flex-wrap gap-2">
			{#each MVAR_MODES as mode}
				<span class="mono-chip">{mode}</span>
			{/each}
		</div>
	</section>

	<!-- 15 Built-in Shaders -->
	<section class="swiss-frame overflow-hidden rounded-xl" id="shaders">
		<div class="flex flex-col gap-3 border-b border-[var(--border)] p-5 sm:p-6">
			<div class="flex flex-wrap items-center justify-between gap-3">
				<span class="eyebrow">03 / Built-in GLSL 450 Shaders · {filteredShaders.length} shown</span>
				<a href="{base}/palette/" class="font-[var(--font-mono)] text-[11px] text-[var(--accent)] hover:underline">
					Open Palette Manager →
				</a>
			</div>
			<div class="flex flex-wrap gap-1.5">
				{#each shaderCategories as cat}
					<button
						type="button"
						onclick={() => (shaderCategory = cat)}
						class="cursor-pointer rounded-md border px-2.5 py-1 font-[var(--font-mono)] text-[11px] transition-colors {shaderCategory ===
						cat
							? 'border-[var(--accent-border)] bg-[var(--accent-soft)] text-[var(--accent)]'
							: 'border-[var(--border)] bg-[var(--surface-solid)] text-[var(--ink-muted)] hover:text-[var(--ink)]'}"
					>
						{cat}
					</button>
				{/each}
			</div>
		</div>

		<div class="grid divide-y divide-[var(--border)] sm:grid-cols-2 sm:divide-y-0 lg:grid-cols-3">
			{#each filteredShaders as shader}
				<div class="border-b border-[var(--border)] p-5 sm:odd:border-r lg:border-r">
					<div class="flex items-start justify-between gap-2">
						<div>
							<h3 class="font-[var(--font-display)] text-base font-semibold text-[var(--ink)]">{shader.title}</h3>
							<div class="font-[var(--font-mono)] text-[10px] text-[var(--ink-muted)]">{shader.fileName}</div>
						</div>
						<span class="mono-chip">{shader.kind}</span>
					</div>
					<p class="mt-2 text-xs leading-relaxed text-[var(--ink-secondary)]">{shader.description}</p>
					<div class="mt-3 flex flex-wrap gap-1.5 font-[var(--font-mono)] text-[10px] text-[var(--ink-muted)]">
						<span>{shader.category}</span>
						{#if shader.paletteSpace !== 'none'}
							<span>·</span>
							<span class="text-[var(--accent)]">{shader.paletteSpace} palette</span>
						{/if}
					</div>
				</div>
			{/each}
		</div>
	</section>
</div>
