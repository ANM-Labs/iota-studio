<script lang="ts">
	import { base } from '$app/paths';
	import { page } from '$app/state';
	import { Command, Menu, Moon, Sun, X } from 'lucide-svelte';
	import { NAV_ITEMS } from '$lib/data/site';
	import { theme } from '$lib/stores/theme.svelte';

	let mobileOpen = $state(false);

	function withBase(href: string) {
		if (!href || href === '/') return `${base}/`;
		return `${base}${href.startsWith('/') ? href : `/${href}`}`;
	}

	function isActive(href: string, matchPrefix?: string) {
		const path = page.url.pathname.replace(base, '') || '/';
		if (matchPrefix) return path.startsWith(matchPrefix);
		if (href === '/') return path === '/';
		return path === href || path.startsWith(href);
	}
</script>

<header
	class="sticky top-0 z-40 border-b border-[var(--border)] bg-[var(--header-bg)] backdrop-blur-xl transition-colors duration-200"
>
	<div class="mx-auto flex h-14 max-w-[1220px] items-center justify-between px-4 sm:px-6">
		<div class="flex items-center gap-6">
			<a
				href={withBase('/')}
				class="flex items-center gap-2.5 font-[var(--font-display)] text-base font-bold tracking-tight text-[var(--ink)]"
				onclick={() => (mobileOpen = false)}
			>
				<img
					src="{base}/icon.png"
					alt="Iota Studio"
					width="24"
					height="24"
					class="h-6 w-6 rounded-md border border-[var(--border-strong)]"
				/>
				<span>Iota Studio<span class="text-[var(--accent)]">.</span></span>
			</a>

			<nav class="hidden items-center gap-1 lg:flex" aria-label="Main navigation">
				{#each NAV_ITEMS.filter((i) => i.href !== '/') as item}
					<a
						href={withBase(item.href)}
						class="rounded-md px-2.5 py-1.5 font-[var(--font-mono)] text-xs tracking-wide transition-colors {isActive(
							item.href,
							item.matchPrefix
						)
							? 'bg-[var(--accent-soft)] text-[var(--accent)]'
							: 'text-[var(--ink-secondary)] hover:bg-[var(--surface-raised)] hover:text-[var(--ink)]'}"
					>
						{item.label === 'Palette Manager' ? 'Palette' : item.label}
					</a>
				{/each}
			</nav>
		</div>

		<div class="flex items-center gap-2">
			<button
				type="button"
				onclick={() => (theme.paletteOpen = true)}
				class="flex h-8 cursor-pointer items-center gap-2 rounded-md border border-[var(--border)] bg-[var(--surface-solid)] px-2.5 font-[var(--font-mono)] text-[11px] text-[var(--ink-muted)] transition-colors hover:border-[var(--accent-border)] hover:text-[var(--ink)]"
				aria-label="Open command palette"
			>
				<Command size={13} />
				<span class="hidden sm:inline">Search</span>
				<kbd class="hidden rounded border border-[var(--border)] px-1 py-0.5 text-[10px] leading-none sm:inline">
					⌘K
				</kbd>
			</button>

			<button
				type="button"
				onclick={() => theme.toggleMode()}
				class="flex h-8 w-8 cursor-pointer items-center justify-center rounded-md border border-[var(--border)] bg-[var(--surface-solid)] text-[var(--ink-secondary)] transition-colors hover:border-[var(--accent-border)] hover:text-[var(--ink)]"
				aria-label={theme.mode === 'dark' ? 'Switch to light theme' : 'Switch to dark theme'}
			>
				{#if theme.mode === 'dark'}
					<Sun size={14} />
				{:else}
					<Moon size={14} />
				{/if}
			</button>

			<button
				type="button"
				onclick={() => (mobileOpen = !mobileOpen)}
				class="flex h-8 w-8 cursor-pointer items-center justify-center rounded-md border border-[var(--border)] bg-[var(--surface-solid)] text-[var(--ink-secondary)] lg:hidden"
				aria-label="Toggle menu"
				aria-expanded={mobileOpen}
			>
				{#if mobileOpen}
					<X size={15} />
				{:else}
					<Menu size={15} />
				{/if}
			</button>
		</div>
	</div>

	{#if mobileOpen}
		<nav class="border-t border-[var(--border)] bg-[var(--surface-solid)] px-4 py-3 lg:hidden" aria-label="Mobile navigation">
			<div class="flex flex-col gap-1">
				{#each NAV_ITEMS as item}
					<a
						href={withBase(item.href)}
						onclick={() => (mobileOpen = false)}
						class="rounded-md px-3 py-2 font-[var(--font-mono)] text-xs tracking-wide transition-colors {isActive(
							item.href,
							item.matchPrefix
						)
							? 'bg-[var(--accent-soft)] text-[var(--accent)]'
							: 'text-[var(--ink-secondary)] hover:bg-[var(--surface-raised)] hover:text-[var(--ink)]'}"
					>
						{item.label}
					</a>
				{/each}
			</div>
		</nav>
	{/if}
</header>
