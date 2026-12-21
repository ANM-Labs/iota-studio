<script lang="ts">
	import { base } from '$app/paths';
	import { ArrowUpRight, BookOpen, Command, Cpu, Download, Layers, Play, Sparkles, Terminal } from 'lucide-svelte';
	import HeroVisualizer from '$lib/components/HeroVisualizer.svelte';
	import Seo from '$lib/components/Seo.svelte';
	import { BUILTIN_SHADERS, DOCS_NAV, ELEMENTS, SITE } from '$lib/data/site';
	import { theme } from '$lib/stores/theme.svelte';

	const highlights = [
		{
			icon: Cpu,
			label: '01 / Engine',
			title: 'C++20 · OpenGL 4.5 / GLES 3 / WebGL2',
			body: 'HDR16F rendering, Jimenez 6-mip bloom, ACES tonemapping, and shared GPU core across desktop, Android, and WebAssembly.'
		},
		{
			icon: Layers,
			label: '02 / Compositing',
			title: '20 Layers & 26 MVar Modes',
			body: 'SoundKeys frequency bands, 3D GPU particles, SDF shapes, synced karaoke lyrics, Null rigging, and Keyframe Graph Editor.'
		},
		{
			icon: Sparkles,
			label: '03 / Shaders & Lua',
			title: 'Custom GLSL 450 & Lua 5.4',
			body: 'Live-edited Post-FX/generator shaders with @param controls, OKLab palettes, and sandboxed Lua per-frame hooks.'
		},
		{
			icon: Terminal,
			label: '04 / Automation',
			title: 'MCP Server & GPU Export',
			body: 'Optional stdio MCP bridge for AI-assisted visualizer authoring, plus hardware FFmpeg NVENC, AMF, QSV & VA-API export.'
		}
	];

	const platforms = [
		{ name: 'Windows', spec: 'x64 · OpenGL 4.5', note: 'Inno Setup installer & MCP edition' },
		{ name: 'Linux', spec: 'x86_64 · Wayland / X11', note: 'AppImage, .deb, .rpm, Arch PKGBUILD' },
		{ name: 'Android', spec: 'ARM64 · GLES 3.0', note: 'Release APK with touch Studio UI' },
		{ name: 'WebAssembly', spec: 'Browser · WebGL2', note: 'Full Studio running locally in browser' }
	];
</script>

<Seo title="{SITE.name} — {SITE.tagline}" description={SITE.description} />

<div class="space-y-6">
	<!-- 00 / Editorial Hero -->
	<section class="grid gap-4 lg:grid-cols-[1.1fr_1.15fr] lg:items-stretch">
		<div class="swiss-frame flex flex-col justify-between rounded-xl p-6 sm:p-8 lg:p-10">
			<div>
				<div class="mb-7 flex flex-wrap items-center justify-between gap-2 border-b border-[var(--border)] pb-3">
					<span class="eyebrow eyebrow-accent">00 / {SITE.repoOwner} · Open Source</span>
					<button
						type="button"
						onclick={() => (theme.paletteOpen = true)}
						class="hidden cursor-pointer items-center gap-1.5 font-[var(--font-mono)] text-[11px] text-[var(--ink-muted)] hover:text-[var(--ink)] sm:inline-flex"
					>
						<Command size={11} />
						⌘K
					</button>
				</div>

				<h1 class="font-[var(--font-display)] text-5xl font-bold tracking-tight text-[var(--ink)] sm:text-6xl">
					Iota Studio<span class="text-[var(--accent)]">.</span>
				</h1>
				<p class="mt-2 font-[var(--font-serif)] text-2xl italic text-[var(--ink-muted)] sm:text-3xl">
					audio-reactive visualizers, engineered natively.
				</p>

				<p class="mt-5 max-w-xl text-sm leading-relaxed text-[var(--ink-secondary)] sm:text-base">
					{SITE.description}
				</p>
			</div>

			<div class="mt-8 flex flex-wrap items-center gap-3">
				<a
					href="{base}/studio/"
					class="inline-flex items-center gap-2 rounded-lg bg-[var(--accent)] px-4 py-2.5 text-sm font-semibold text-[var(--accent-on)] transition-transform duration-150 hover:-translate-y-0.5"
				>
					<Play size={15} />
					Launch Web Studio
				</a>
				<a
					href="{base}/download/"
					class="inline-flex items-center gap-2 rounded-lg border border-[var(--border-strong)] bg-[var(--surface-solid)] px-4 py-2.5 text-sm font-medium text-[var(--ink)] transition-colors hover:border-[var(--accent-border)]"
				>
					<Download size={15} />
					Download
				</a>
				<a
					href="{base}/docs/"
					class="inline-flex items-center gap-1.5 rounded-lg px-3 py-2.5 text-sm font-medium text-[var(--ink-secondary)] transition-colors hover:text-[var(--ink)]"
				>
					<BookOpen size={15} />
					Docs
				</a>
			</div>
		</div>

		<HeroVisualizer />
	</section>

	<!-- 01 / Core Capabilities -->
	<section class="grid gap-4 sm:grid-cols-2 lg:grid-cols-4" aria-label="Core capabilities">
		{#each highlights as item}
			{@const Icon = item.icon}
			<div class="swiss-frame rounded-xl p-5 sm:p-6">
				<div class="mb-3 flex items-center justify-between">
					<span class="eyebrow">{item.label}</span>
					<Icon size={15} class="text-[var(--accent)]" />
				</div>
				<h2 class="font-[var(--font-display)] text-base font-semibold text-[var(--ink)]">{item.title}</h2>
				<p class="mt-2 text-xs leading-relaxed text-[var(--ink-secondary)]">{item.body}</p>
			</div>
		{/each}
	</section>

	<!-- 02 / Platform Strip -->
	<section class="swiss-frame overflow-hidden rounded-xl" aria-label="Supported platforms">
		<div class="flex items-center justify-between border-b border-[var(--border)] px-5 py-3.5 sm:px-6">
			<span class="eyebrow">02 / Cross-Platform Runtime</span>
			<a href="{base}/download/" class="inline-flex items-center gap-1 font-[var(--font-mono)] text-[11px] text-[var(--ink-secondary)] hover:text-[var(--accent)]">
				Releases <ArrowUpRight size={13} />
			</a>
		</div>
		<div class="grid divide-y divide-[var(--border)] sm:grid-cols-2 sm:divide-y-0 lg:grid-cols-4">
			{#each platforms as p}
				<div class="border-b border-[var(--border)] p-5 sm:odd:border-r lg:border-r lg:border-b-0 lg:last:border-r-0">
					<div class="font-[var(--font-display)] text-lg font-semibold text-[var(--ink)]">{p.name}</div>
					<div class="mt-0.5 font-[var(--font-mono)] text-[11px] text-[var(--accent)]">{p.spec}</div>
					<p class="mt-2 text-xs text-[var(--ink-secondary)]">{p.note}</p>
				</div>
			{/each}
		</div>
	</section>

	<!-- 03 / Quick Stats & Docs Index -->
	<section class="grid gap-4 lg:grid-cols-[1fr_1.4fr]">
		<div class="swiss-frame flex flex-col justify-between rounded-xl p-6">
			<div>
				<span class="eyebrow eyebrow-accent">03 / By The Numbers</span>
				<div class="mt-5 grid grid-cols-2 gap-4">
					<div class="rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-4">
						<div class="font-[var(--font-display)] text-3xl font-bold text-[var(--ink)] tabular">{ELEMENTS.length}</div>
						<div class="mt-1 font-[var(--font-mono)] text-[10px] uppercase tracking-wider text-[var(--ink-muted)]">Layer Types</div>
					</div>
					<div class="rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-4">
						<div class="font-[var(--font-display)] text-3xl font-bold text-[var(--ink)] tabular">26</div>
						<div class="mt-1 font-[var(--font-mono)] text-[10px] uppercase tracking-wider text-[var(--ink-muted)]">MVar Modes</div>
					</div>
					<div class="rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-4">
						<div class="font-[var(--font-display)] text-3xl font-bold text-[var(--ink)] tabular">{BUILTIN_SHADERS.length}</div>
						<div class="mt-1 font-[var(--font-mono)] text-[10px] uppercase tracking-wider text-[var(--ink-muted)]">Built-in Shaders</div>
					</div>
					<div class="rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-4">
						<div class="font-[var(--font-display)] text-3xl font-bold text-[var(--ink)] tabular">{DOCS_NAV.length}</div>
						<div class="mt-1 font-[var(--font-mono)] text-[10px] uppercase tracking-wider text-[var(--ink-muted)]">Doc Guides</div>
					</div>
				</div>
			</div>
			<a
				href="{base}/features/"
				class="mt-5 inline-flex items-center gap-1.5 font-[var(--font-mono)] text-xs text-[var(--accent)] hover:underline"
			>
				Explore full element &amp; shader catalog <ArrowUpRight size={13} />
			</a>
		</div>

		<div class="swiss-frame rounded-xl p-6">
			<div class="mb-4 flex items-center justify-between border-b border-[var(--border)] pb-3">
				<span class="eyebrow">04 / Documentation</span>
				<a href="{base}/docs/" class="inline-flex items-center gap-1 font-[var(--font-mono)] text-[11px] text-[var(--ink-secondary)] hover:text-[var(--accent)]">
					All guides <ArrowUpRight size={13} />
				</a>
			</div>
			<div class="grid gap-2.5 sm:grid-cols-2">
				{#each DOCS_NAV.slice(0, 6) as doc}
					<a
						href="{base}{doc.href}"
						class="group rounded-lg border border-[var(--border)] bg-[var(--surface-solid)] p-3.5 transition-colors hover:border-[var(--accent-border)]"
					>
						<div class="flex items-center justify-between gap-2">
							<span class="font-[var(--font-display)] text-sm font-semibold text-[var(--ink)] group-hover:text-[var(--accent)]">
								{doc.title}
							</span>
							<ArrowUpRight size={13} class="shrink-0 text-[var(--ink-muted)] group-hover:text-[var(--accent)]" />
						</div>
						<p class="mt-1 line-clamp-2 text-[11px] leading-relaxed text-[var(--ink-muted)]">{doc.summary}</p>
					</a>
				{/each}
			</div>
		</div>
	</section>
</div>
