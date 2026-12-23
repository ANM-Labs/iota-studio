<script lang="ts">
	import { base } from '$app/paths';
	import { page } from '$app/state';
	import { ArrowLeft, ArrowRight, BookOpen } from 'lucide-svelte';
	import { DOCS_NAV, type DocsNavItem } from '$lib/data/site';

	let { children } = $props();

	const sections: DocsNavItem['section'][] = [
		'Start Here',
		'Core Reference',
		'Guides & Integrations',
		'Platform & Dev'
	];

	function withBase(href: string) {
		return `${base}${href.startsWith('/') ? href : `/${href}`}`;
	}

	const currentPath = $derived.by(() => {
		const raw = page.url.pathname.replace(base, '') || '/';
		return raw.endsWith('/') ? raw : `${raw}/`;
	});

	const currentIndex = $derived(DOCS_NAV.findIndex((d) => d.href === currentPath));
	const prevDoc = $derived(currentIndex > 0 ? DOCS_NAV[currentIndex - 1] : null);
	const nextDoc = $derived(
		currentIndex >= 0 && currentIndex < DOCS_NAV.length - 1 ? DOCS_NAV[currentIndex + 1] : null
	);
</script>

<div class="grid gap-6 lg:grid-cols-[248px_1fr]">
	<aside class="lg:sticky lg:top-20 lg:self-start">
		<div class="swiss-frame rounded-xl p-4">
			<div class="mb-3 flex items-center gap-2 border-b border-[var(--border)] pb-2.5">
				<BookOpen size={13} class="text-[var(--accent)]" />
				<span class="eyebrow">Documentation</span>
			</div>

			<div class="space-y-4">
				{#each sections as section}
					{@const items = DOCS_NAV.filter((d) => d.section === section)}
					<div>
						<div class="mb-1.5 font-[var(--font-mono)] text-[10px] uppercase tracking-wider text-[var(--ink-muted)]">
							{section}
						</div>
						<ul class="space-y-0.5">
							{#each items as item}
								<li>
									<a
										href={withBase(item.href)}
										class="block rounded-md px-2.5 py-1.5 text-xs transition-colors {currentPath ===
										item.href
											? 'bg-[var(--accent-soft)] font-medium text-[var(--accent)]'
											: 'text-[var(--ink-secondary)] hover:bg-[var(--surface-raised)] hover:text-[var(--ink)]'}"
									>
										{item.title}
									</a>
								</li>
							{/each}
						</ul>
					</div>
				{/each}
			</div>
		</div>
	</aside>

	<div class="min-w-0 space-y-5">
		<article class="swiss-frame min-w-0 rounded-xl p-6 sm:p-8 lg:p-10">
			<div class="docs-prose">
				{@render children()}
			</div>
		</article>

		{#if prevDoc || nextDoc}
			<nav class="grid gap-4 sm:grid-cols-2" aria-label="Documentation pagination">
				{#if prevDoc}
					<a href={withBase(prevDoc.href)} class="swiss-frame swiss-frame-hover group rounded-xl p-4">
						<span class="eyebrow flex items-center gap-1.5">
							<ArrowLeft size={12} /> Previous
						</span>
						<div class="mt-1 font-[var(--font-display)] text-sm font-semibold text-[var(--ink)] group-hover:text-[var(--accent)]">
							{prevDoc.title}
						</div>
					</a>
				{:else}
					<div></div>
				{/if}

				{#if nextDoc}
					<a href={withBase(nextDoc.href)} class="swiss-frame swiss-frame-hover group rounded-xl p-4 text-right">
						<span class="eyebrow inline-flex items-center gap-1.5">
							Next <ArrowRight size={12} />
						</span>
						<div class="mt-1 font-[var(--font-display)] text-sm font-semibold text-[var(--ink)] group-hover:text-[var(--accent)]">
							{nextDoc.title}
						</div>
					</a>
				{/if}
			</nav>
		{/if}
	</div>
</div>
