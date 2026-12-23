<script lang="ts">
	import { goto } from '$app/navigation';
	import { base } from '$app/paths';
	import {
		ArrowRight,
		BookOpen,
		Box,
		Download,
		ExternalLink,
		Home,
		Layers,
		LayoutTemplate,
		Moon,
		Palette,
		Play,
		Search,
		Sparkles,
		Sun
	} from 'lucide-svelte';
	import { BUILTIN_SHADERS, DOCS_NAV, ELEMENTS, SITE } from '$lib/data/site';
	import { theme } from '$lib/stores/theme.svelte';

	let query = $state('');
	let activeIndex = $state(0);
	let inputEl = $state<HTMLInputElement | null>(null);

	function withBase(href: string) {
		if (!href || href === '/') return `${base}/`;
		return `${base}${href.startsWith('/') ? href : `/${href}`}`;
	}

	interface PaletteItem {
		id: string;
		group: 'Navigation' | 'Actions' | 'Docs' | 'Elements' | 'Shaders';
		label: string;
		subtitle?: string;
		keywords?: string;
		icon: typeof Home;
		action: () => void | Promise<void>;
	}

	const allItems = $derived.by<PaletteItem[]>(() => {
		const nav: PaletteItem[] = [
			{ id: 'n-home', group: 'Navigation', label: 'Home', subtitle: '/', icon: Home, action: () => navigate('/') },
			{ id: 'n-feat', group: 'Navigation', label: 'Features', subtitle: '/features/', icon: Layers, action: () => navigate('/features/') },
			{ id: 'n-studio', group: 'Navigation', label: 'Web Studio (WASM)', subtitle: '/studio/', icon: Play, action: () => navigate('/studio/') },
			{ id: 'n-tpl', group: 'Navigation', label: 'Templates', subtitle: '/templates/', icon: LayoutTemplate, action: () => navigate('/templates/') },
			{ id: 'n-dl', group: 'Navigation', label: 'Download', subtitle: '/download/', icon: Download, action: () => navigate('/download/') },
			{ id: 'n-docs', group: 'Navigation', label: 'Documentation', subtitle: '/docs/', icon: BookOpen, action: () => navigate('/docs/') },
			{ id: 'n-pal', group: 'Navigation', label: 'GLSL Palette Manager', subtitle: '/palette/', icon: Palette, action: () => navigate('/palette/') }
		];

		const actions: PaletteItem[] = [
			{
				id: 'a-theme',
				group: 'Actions',
				label: theme.mode === 'dark' ? 'Switch to Light Paper theme' : 'Switch to Dark Studio theme',
				subtitle: 'Appearance',
				icon: theme.mode === 'dark' ? Sun : Moon,
				action: () => {
					theme.toggleMode();
					close();
				}
			},
			{
				id: 'a-shader',
				group: 'Actions',
				label: `Ambient WebGL shader: ${theme.shaderEnabled ? 'On → Off' : 'Off → On'}`,
				subtitle: 'Visual effects',
				icon: Sparkles,
				action: () => {
					theme.toggleShader();
					close();
				}
			},
			{
				id: 'a-gh',
				group: 'Actions',
				label: 'Open GitHub Repository',
				subtitle: `${SITE.repoOwner}/${SITE.repoName}`,
				icon: ExternalLink,
				action: () => {
					window.open(SITE.repoUrl, '_blank', 'noopener,noreferrer');
					close();
				}
			}
		];

		const docs: PaletteItem[] = DOCS_NAV.map((doc) => ({
			id: `d-${doc.href}`,
			group: 'Docs',
			label: doc.title,
			subtitle: doc.section,
			keywords: doc.summary,
			icon: BookOpen,
			action: () => navigate(doc.href)
		}));

		const elements: PaletteItem[] = ELEMENTS.map((el) => ({
			id: `e-${el.name}`,
			group: 'Elements',
			label: el.name,
			subtitle: el.category,
			keywords: el.summary,
			icon: Box,
			action: () => navigate(`/features/?q=${encodeURIComponent(el.name)}`)
		}));

		const shaders: PaletteItem[] = BUILTIN_SHADERS.map((sh) => ({
			id: `s-${sh.id}`,
			group: 'Shaders',
			label: sh.title,
			subtitle: `${sh.kind} · ${sh.category}`,
			keywords: `${sh.fileName} ${sh.description}`,
			icon: Sparkles,
			action: () => navigate('/features/#shaders')
		}));

		return [...nav, ...actions, ...docs, ...elements, ...shaders];
	});

	const filtered = $derived.by(() => {
		const q = query.trim().toLowerCase();
		if (!q) return allItems.filter((i) => i.group !== 'Elements' && i.group !== 'Shaders');
		return allItems.filter((i) =>
			`${itemText(i)}`.includes(q)
		);
	});

	function itemText(i: PaletteItem) {
		return `${i.label} ${i.subtitle ?? ''} ${i.group} ${i.keywords ?? ''}`.toLowerCase();
	}

	const groups = $derived.by(() => {
		const order: PaletteItem['group'][] = ['Navigation', 'Actions', 'Docs', 'Elements', 'Shaders'];
		return order
			.map((name) => ({ name, items: filtered.filter((i) => i.group === name) }))
			.filter((g) => g.items.length > 0);
	});

	function close() {
		theme.paletteOpen = false;
		query = '';
		activeIndex = 0;
	}

	function navigate(href: string) {
		close();
		void goto(withBase(href));
	}

	function handleKeydown(e: KeyboardEvent) {
		if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 'k') {
			e.preventDefault();
			theme.paletteOpen = !theme.paletteOpen;
			if (theme.paletteOpen) {
				query = '';
				activeIndex = 0;
			}
			return;
		}
		if (!theme.paletteOpen) return;
		if (e.key === 'Escape') {
			e.preventDefault();
			close();
		} else if (e.key === 'ArrowDown') {
			e.preventDefault();
			if (filtered.length > 0) activeIndex = (activeIndex + 1) % filtered.length;
		} else if (e.key === 'ArrowUp') {
			e.preventDefault();
			if (filtered.length > 0) activeIndex = (activeIndex - 1 + filtered.length) % filtered.length;
		} else if (e.key === 'Enter' && filtered[activeIndex]) {
			e.preventDefault();
			void filtered[activeIndex].action();
		}
	}

	$effect(() => {
		if (theme.paletteOpen) requestAnimationFrame(() => inputEl?.focus());
	});

	$effect(() => {
		void query;
		activeIndex = 0;
	});
</script>

<svelte:window onkeydown={handleKeydown} />

{#if theme.paletteOpen}
	<div
		class="fixed inset-0 z-50 flex items-start justify-center bg-black/60 px-4 pt-[13vh] backdrop-blur-sm"
		role="dialog"
		aria-modal="true"
		aria-label="Command palette"
		tabindex="-1"
		onclick={(e) => {
			if (e.target === e.currentTarget) close();
		}}
		onkeydown={(e) => {
			if (e.key === 'Escape') close();
		}}
	>
		<div
			class="w-full max-w-xl overflow-hidden rounded-xl border border-[var(--border-strong)] bg-[var(--surface-solid)] shadow-2xl"
			data-lenis-prevent
		>
			<div class="flex items-center gap-3 border-b border-[var(--border)] px-4 py-3">
				<Search size={16} class="shrink-0 text-[var(--ink-muted)]" />
				<input
					bind:this={inputEl}
					bind:value={query}
					type="text"
					placeholder="Search pages, 12 docs, 20 elements, 15 shaders..."
					class="w-full bg-transparent text-sm text-[var(--ink)] placeholder:text-[var(--ink-muted)] focus:outline-none"
				/>
				<button
					type="button"
					onclick={close}
					class="rounded border border-[var(--border)] px-1.5 py-0.5 font-[var(--font-mono)] text-[10px] text-[var(--ink-muted)]"
				>
					ESC
				</button>
			</div>

			<div class="max-h-[58vh] overflow-y-auto p-2">
				{#if filtered.length === 0}
					<p class="px-3 py-8 text-center font-[var(--font-mono)] text-xs text-[var(--ink-muted)]">
						No matches for "{query}".
					</p>
				{:else}
					{#each groups as group}
						<div class="mb-2 last:mb-0">
							<div class="px-2.5 py-1.5 font-[var(--font-mono)] text-[10px] uppercase tracking-wider text-[var(--ink-muted)]">
								{group.name}
							</div>
							{#each group.items as item}
								{@const flatIndex = filtered.findIndex((f) => f.id === item.id)}
								{@const Icon = item.icon}
								<button
									type="button"
									onmouseenter={() => (activeIndex = flatIndex)}
									onclick={() => void item.action()}
									class="flex w-full cursor-pointer items-center justify-between gap-3 rounded-lg px-2.5 py-2 text-left transition-colors {activeIndex ===
									flatIndex
										? 'bg-[var(--accent-soft)] text-[var(--ink)]'
										: 'text-[var(--ink-secondary)] hover:bg-[var(--surface-raised)]'}"
								>
									<span class="flex min-w-0 items-center gap-2.5">
										<Icon
											size={15}
											class={activeIndex === flatIndex ? 'shrink-0 text-[var(--accent)]' : 'shrink-0 text-[var(--ink-muted)]'}
										/>
										<span class="truncate text-sm">{item.label}</span>
									</span>
									<span class="flex shrink-0 items-center gap-2">
										{#if item.subtitle}
											<span class="hidden font-[var(--font-mono)] text-[11px] text-[var(--ink-muted)] sm:inline">
												{item.subtitle}
											</span>
										{/if}
										{#if activeIndex === flatIndex}
											<ArrowRight size={13} class="text-[var(--accent)]" />
										{/if}
									</span>
								</button>
							{/each}
						</div>
					{/each}
				{/if}
			</div>

			<div class="flex items-center justify-between border-t border-[var(--border)] bg-[var(--bg-elevated)] px-4 py-2 font-[var(--font-mono)] text-[10px] text-[var(--ink-muted)]">
				<span>↑↓ navigate · ↵ select · esc close</span>
				<span>Iota Studio</span>
			</div>
		</div>
	</div>
{/if}
