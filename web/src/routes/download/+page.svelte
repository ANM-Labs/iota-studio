<script lang="ts">
	import { base } from '$app/paths';
	import { onMount } from 'svelte';
	import { Download, ExternalLink, ShieldCheck } from 'lucide-svelte';
	import Seo from '$lib/components/Seo.svelte';
	import SystemRequirements from '$lib/components/SystemRequirements.svelte';
	import { SITE } from '$lib/data/site';

	interface ReleaseAsset {
		name: string;
		size: number;
		browser_download_url: string;
	}

	let platform = $state<'windows' | 'linux' | 'android'>('windows');
	let edition = $state<'standard' | 'mcp'>('standard');
	let tag = $state(`v${SITE.fallbackVersion}`);
	let releaseUrl = $state(`${SITE.releasesUrl}/latest`);
	let assets = $state<ReleaseAsset[]>([]);

	onMount(async () => {
		const ua = navigator.userAgent.toLowerCase();
		if (ua.includes('android')) platform = 'android';
		else if (ua.includes('linux')) platform = 'linux';

		try {
			const res = await fetch(SITE.apiLatestUrl, {
				headers: { Accept: 'application/vnd.github+json' }
			});
			if (res.ok) {
				const data = (await res.json()) as {
					tag_name?: string;
					html_url?: string;
					assets?: ReleaseAsset[];
				};
				if (data.tag_name) tag = data.tag_name;
				if (data.html_url) releaseUrl = data.html_url;
				if (Array.isArray(data.assets)) assets = data.assets;
			}
		} catch {
			// Keep fallback version
		}
	});

	function formatBytes(bytes: number) {
		if (!bytes) return '';
		const mb = bytes / (1024 * 1024);
		return mb >= 1 ? `${mb.toFixed(1)} MB` : `${Math.round(bytes / 1024)} KB`;
	}

	const ver = $derived(tag.replace(/^v/, ''));
	const baseDl = $derived(`${SITE.releasesUrl}/download/${tag}`);

	const matchingAssets = $derived.by(() => {
		return assets.filter((a) => {
			const n = a.name.toLowerCase();
			if (n.includes('sha256')) return false;
			const isMcp = n.includes('mcp');
			if (platform === 'windows') {
				return (n.endsWith('.exe') || n.includes('win')) && isMcp === (edition === 'mcp');
			}
			if (platform === 'linux') {
				return (
					(n.endsWith('.appimage') || n.endsWith('.tar.gz') || n.endsWith('.tar.xz') || n.endsWith('.tgz') || n.includes('linux')) &&
					isMcp === (edition === 'mcp')
				);
			}
			return n.endsWith('.apk');
		});
	});

	const shaAsset = $derived(assets.find((a) => a.name.toLowerCase().includes('sha256')));
</script>

<Seo
	title="Download — {SITE.name}"
	description="Download Iota Studio for Windows (x64), Linux (x86_64), and Android (ARM64), or launch the WebAssembly edition."
/>

<div class="space-y-6">
	<header class="swiss-frame rounded-xl p-6 sm:p-8">
		<div class="flex flex-wrap items-center justify-between gap-4">
			<div>
				<span class="eyebrow eyebrow-accent">00 / Releases</span>
				<h1 class="mt-2 font-[var(--font-display)] text-4xl font-bold tracking-tight text-[var(--ink)] sm:text-5xl">
					Download Iota Studio<span class="text-[var(--accent)]">.</span>
				</h1>
				<p class="mt-3 max-w-2xl text-sm leading-relaxed text-[var(--ink-secondary)] sm:text-base">
					Latest builds from GitHub Releases, or <a href="{base}/studio/" class="text-[var(--accent)] hover:underline">run directly in your browser →</a>
				</p>
			</div>

			<div class="rounded-xl border border-[var(--border)] bg-[var(--surface-solid)] px-4 py-3 text-xs">
				<div class="eyebrow">Active Release</div>
				<div class="mt-1 flex items-center gap-2 font-[var(--font-mono)] text-sm font-semibold text-[var(--ink)] tabular">
					<span>{tag}</span>
					<a href={releaseUrl} target="_blank" rel="noopener noreferrer" class="text-xs font-normal text-[var(--accent)] hover:underline">
						Notes <ExternalLink size={11} class="inline" />
					</a>
				</div>
			</div>
		</div>

		<div class="mt-6 flex flex-wrap items-center gap-3 border-t border-[var(--border)] pt-5">
			<div class="inline-flex rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-1" role="tablist">
				{#each [['windows', 'Windows (x64)'], ['linux', 'Linux (x86_64)'], ['android', 'Android (ARM64)']] as [key, label]}
					<button
						type="button"
						onclick={() => (platform = key as typeof platform)}
						class="cursor-pointer rounded-md px-3.5 py-1.5 font-[var(--font-mono)] text-xs transition-colors {platform ===
						key
							? 'bg-[var(--accent-soft)] text-[var(--accent)]'
							: 'text-[var(--ink-muted)] hover:text-[var(--ink)]'}"
					>
						{label}
					</button>
				{/each}
			</div>

			{#if platform !== 'android'}
				<div class="inline-flex rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-1">
					<button
						type="button"
						onclick={() => (edition = 'standard')}
						class="cursor-pointer rounded-md px-3 py-1.5 font-[var(--font-mono)] text-xs transition-colors {edition ===
						'standard'
							? 'bg-[var(--accent-soft)] text-[var(--accent)]'
							: 'text-[var(--ink-muted)] hover:text-[var(--ink)]'}"
					>
						Standard
					</button>
					<button
						type="button"
						onclick={() => (edition = 'mcp')}
						class="cursor-pointer rounded-md px-3 py-1.5 font-[var(--font-mono)] text-xs transition-colors {edition ===
						'mcp'
							? 'bg-[var(--accent-soft)] text-[var(--accent)]'
							: 'text-[var(--ink-muted)] hover:text-[var(--ink)]'}"
					>
						MCP Edition
					</button>
				</div>
			{/if}

			<a
				href={shaAsset?.browser_download_url ?? `${baseDl}/SHA256SUMS.txt`}
				target="_blank"
				rel="noopener noreferrer"
				class="ml-auto inline-flex items-center gap-1.5 font-[var(--font-mono)] text-[11px] text-[var(--ink-muted)] hover:text-[var(--accent)]"
			>
				<ShieldCheck size={13} />
				SHA256SUMS.txt
			</a>
		</div>
	</header>

	<section class="swiss-frame rounded-xl p-6 sm:p-8">
		{#if matchingAssets.length > 0}
			<div class="space-y-2.5">
				{#each matchingAssets as asset}
					<a
						href={asset.browser_download_url}
						target="_blank"
						rel="noopener noreferrer"
						class="flex flex-wrap items-center justify-between gap-3 rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-4 transition-colors hover:border-[var(--accent-border)] hover:bg-[var(--accent-soft)]"
					>
						<span class="flex items-center gap-2.5 font-[var(--font-mono)] text-sm font-medium text-[var(--ink)]">
							<Download size={16} class="text-[var(--accent)]" />
							{asset.name}
						</span>
						<span class="font-[var(--font-mono)] text-xs text-[var(--ink-muted)] tabular">
							{formatBytes(asset.size)}
						</span>
					</a>
				{/each}
			</div>
		{:else}
			<div class="flex flex-col justify-between gap-4 sm:flex-row sm:items-center">
				<div>
					<span class="eyebrow eyebrow-accent">{platform} · {platform === 'android' ? 'ARM64 APK' : edition}</span>
					<h2 class="mt-2 font-[var(--font-display)] text-2xl font-bold text-[var(--ink)]">
						{#if platform === 'windows'}
							IotaStudio-{edition === 'mcp' ? 'MCP-' : ''}Setup-{ver}.exe
						{:else if platform === 'linux'}
							IotaStudio {ver} (AppImage / .tar.gz)
						{:else}
							IotaStudio {ver} Android APK
						{/if}
					</h2>
					<p class="mt-1.5 text-sm text-[var(--ink-secondary)]">
						View all packaged builds and release notes on GitHub Releases.
					</p>
				</div>
				<a
					href={releaseUrl}
					target="_blank"
					rel="noopener noreferrer"
					class="inline-flex shrink-0 items-center gap-2 rounded-lg bg-[var(--accent)] px-5 py-2.5 text-sm font-semibold text-[var(--accent-on)]"
				>
					<Download size={15} />
					Open Releases
				</a>
			</div>
		{/if}
	</section>

	<SystemRequirements />
</div>
