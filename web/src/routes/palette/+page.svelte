<script lang="ts">
	import { base } from '$app/paths';
	import { Check, Copy, Plus, Trash2 } from 'lucide-svelte';
	import Seo from '$lib/components/Seo.svelte';
	import { SITE } from '$lib/data/site';

	type Space = 'oklab' | 'linear' | 'srgb';
	interface ColorEntry {
		id: number;
		name: string;
		v: [number, number, number];
		sp: Space;
	}

	const DEFAULT_SAMPLE = `const vec3 BG     = vec3(0.0350, 0.0430, 0.0680);
const vec3 CYAN   = vec3(0.1600, 0.7800, 0.8900);
const vec3 INDIGO = vec3(0.3200, 0.3600, 0.9200);
const vec3 ROSE   = vec3(0.9200, 0.2800, 0.4800);`;

	const OKLAB_SAMPLE = `const vec3 DEEP  = vec3(0.1800, -0.0200, -0.0450);
const vec3 TEAL  = vec3(0.6800, -0.1100, -0.0350);
const vec3 ICE   = vec3(0.8600, -0.0450, -0.0600);
const vec3 VIOLET = vec3(0.5600, 0.1100, -0.1750);`;

	let nextId = 1;
	let sourceText = $state(DEFAULT_SAMPLE);
	let loadSpace = $state<Space>('linear');
	let rgbRange = $state<'1' | '2'>('1');
	let formatMode = $state<'aligned' | 'multi'>('aligned');
	let decimals = $state(4);
	let floatSuffix = $state<'' | 'f'>('');
	let copied = $state(false);
	let colors = $state<ColorEntry[]>(parseGlsl(DEFAULT_SAMPLE, 'linear'));

	function clamp(x: number) {
		return Math.min(1, Math.max(0, x));
	}
	function encSrgb(x: number) {
		const c = clamp(x);
		return c <= 0.0031308 ? 12.92 * c : 1.055 * Math.pow(c, 1 / 2.4) - 0.055;
	}
	function decSrgb(x: number) {
		return x <= 0.04045 ? x / 12.92 : Math.pow((x + 0.055) / 1.055, 2.4);
	}
	function toLinear(c: ColorEntry): [number, number, number] {
		if (c.sp === 'linear') return c.v;
		if (c.sp === 'srgb') return [decSrgb(c.v[0]), decSrgb(c.v[1]), decSrgb(c.v[2])];
		const [L, a, b] = c.v;
		const l = Math.pow(L + 0.3963377774 * a + 0.2158037573 * b, 3);
		const m = Math.pow(L - 0.1055613458 * a - 0.0638541728 * b, 3);
		const s = Math.pow(L - 0.0894841775 * a - 1.291485548 * b, 3);
		return [
			4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
			-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
			-0.0041960863 * l - 0.7034186147 * m + 1.707614701 * s
		];
	}
	function toHex(c: ColorEntry): string {
		const srgb =
			c.sp === 'srgb'
				? c.v.map(clamp)
				: toLinear(c).map(encSrgb);
		return (
			'#' +
			srgb
				.map((x) => Math.round(x * 255).toString(16).padStart(2, '0'))
				.join('')
		);
	}
	function fromHex(h: string, sp: Space): [number, number, number] {
		const s: [number, number, number] = [
			parseInt(h.slice(1, 3), 16) / 255,
			parseInt(h.slice(3, 5), 16) / 255,
			parseInt(h.slice(5, 7), 16) / 255
		];
		if (sp === 'srgb') return s;
		const r: [number, number, number] = [decSrgb(s[0]), decSrgb(s[1]), decSrgb(s[2])];
		if (sp === 'linear') return r;
		const l = Math.cbrt(0.4122214708 * r[0] + 0.5363325363 * r[1] + 0.0514459929 * r[2]);
		const m = Math.cbrt(0.2119034982 * r[0] + 0.6806995451 * r[1] + 0.1073969566 * r[2]);
		const q = Math.cbrt(0.0883024619 * r[0] + 0.2817188376 * r[1] + 0.6299787005 * r[2]);
		return [
			0.2104542553 * l + 0.793617785 * m - 0.0040720468 * q,
			1.9779984951 * l - 2.428592205 * m + 0.4505937099 * q,
			0.0259040371 * l + 0.7827717662 * m - 0.808675766 * q
		];
	}
	function isOutOfGamut(c: ColorEntry): boolean {
		return toLinear(c).some((x) => x < -0.0005 || x > 1.0005);
	}
	function parseGlsl(text: string, sp: Space): ColorEntry[] {
		const re = /const\s+vec3\s+(\w+)\s*=\s*vec3\s*\(([^)]*)\)\s*;/g;
		const result: ColorEntry[] = [];
		let m: RegExpExecArray | null;
		while ((m = re.exec(text))) {
			let p = m[2]
				.split(',')
				.map((s) => parseFloat(s.replace(/f\s*$/i, '')))
				.filter((n) => !Number.isNaN(n));
			if (p.length === 1) p = [p[0], p[0], p[0]];
			if (p.length >= 3) {
				result.push({ id: nextId++, name: m[1], v: [p[0], p[1], p[2]], sp });
			}
		}
		return result;
	}
	function fmtNum(n: number) {
		let s = n.toFixed(decimals);
		if (floatSuffix === 'f' && !s.includes('.')) s += '.0';
		return s + floatSuffix;
	}

	const gradientBg = $derived.by(() => {
		if (colors.length === 0) return 'transparent';
		if (colors.length === 1) return toHex(colors[0]);
		return `linear-gradient(90deg, ${colors
			.map((c, i) => `${toHex(c)} ${(i / (colors.length - 1)) * 100}%`)
			.join(', ')})`;
	});

	const glslOutput = $derived.by(() => {
		const pad = Math.max(0, ...colors.map((c) => c.name.length));
		return colors
			.map((c) => {
				const n = c.v.map(fmtNum);
				if (formatMode === 'multi') {
					return `const vec3 ${c.name} = vec3(\n    ${n[0]},\n    ${n[1]},\n    ${n[2]}\n);`;
				}
				return `const vec3 ${c.name.padEnd(pad)} = vec3(${n.join(', ')});`;
			})
			.join(formatMode === 'multi' ? '\n\n' : '\n');
	});

	const rgbBounds = $derived(rgbRange === '2' ? [-0.5, 2] : [-0.25, 1]);

	async function copyOutput() {
		try {
			await navigator.clipboard.writeText(glslOutput);
			copied = true;
			setTimeout(() => (copied = false), 1800);
		} catch {
			copied = false;
		}
	}
</script>

<Seo
	title="GLSL Palette Manager — {SITE.name}"
	description="Paste const vec3 declarations, tweak colors in OKLab, linear RGB, or sRGB, and copy formatted GLSL back into Iota Studio."
/>

<div class="space-y-5">
	<header class="swiss-frame rounded-xl p-6 sm:p-8">
		<div class="flex flex-wrap items-start justify-between gap-4">
			<div>
				<span class="eyebrow eyebrow-accent">00 / Web Tool · Shader Authoring</span>
				<h1 class="mt-2 font-[var(--font-display)] text-4xl font-bold tracking-tight text-[var(--ink)] sm:text-5xl">
					GLSL Palette Manager<span class="text-[var(--accent)]">.</span>
				</h1>
				<p class="mt-2 max-w-2xl text-sm text-[var(--ink-secondary)]">
					Paste <code>const vec3</code> declarations, tweak in OKLab / linear RGB / sRGB, and copy formatted GLSL straight back into Iota Studio.
				</p>
			</div>
			<div class="flex flex-wrap gap-2 text-xs">
				<button
					type="button"
					onclick={() => {
						sourceText = DEFAULT_SAMPLE;
						loadSpace = 'linear';
						colors = parseGlsl(DEFAULT_SAMPLE, 'linear');
					}}
					class="cursor-pointer rounded-md border border-[var(--border)] bg-[var(--surface-solid)] px-3 py-1.5 font-[var(--font-mono)] text-[var(--ink-secondary)] hover:text-[var(--ink)]"
				>
					Linear Sample
				</button>
				<button
					type="button"
					onclick={() => {
						sourceText = OKLAB_SAMPLE;
						loadSpace = 'oklab';
						colors = parseGlsl(OKLAB_SAMPLE, 'oklab');
					}}
					class="cursor-pointer rounded-md border border-[var(--border)] bg-[var(--surface-solid)] px-3 py-1.5 font-[var(--font-mono)] text-[var(--ink-secondary)] hover:text-[var(--ink)]"
				>
					OKLab Sample
				</button>
				<a
					href="{base}/docs/shaders/"
					class="rounded-md border border-[var(--accent-border)] bg-[var(--accent-soft)] px-3 py-1.5 font-[var(--font-mono)] text-[var(--accent)]"
				>
					Shader Guide →
				</a>
			</div>
		</div>
	</header>

	<section class="swiss-frame rounded-xl p-5">
		<textarea
			bind:value={sourceText}
			spellcheck="false"
			rows="5"
			class="w-full resize-y rounded-lg border border-[var(--border)] bg-[var(--bg-elevated)] p-3 font-[var(--font-mono)] text-xs leading-relaxed text-[var(--ink)] focus:border-[var(--accent-border)] focus:outline-none"
		></textarea>
		<div class="mt-3 flex flex-wrap items-center gap-2.5 text-xs">
			<label class="flex items-center gap-2 text-[var(--ink-secondary)]">
				<span>Space</span>
				<select bind:value={loadSpace} class="rounded-md border border-[var(--border)] bg-[var(--surface-solid)] px-2.5 py-1.5 text-[var(--ink)]">
					<option value="oklab">OKLab</option>
					<option value="linear">linear RGB</option>
					<option value="srgb">sRGB</option>
				</select>
			</label>
			<button
				type="button"
				onclick={() => (colors = parseGlsl(sourceText, loadSpace))}
				class="cursor-pointer rounded-md bg-[var(--accent)] px-3.5 py-1.5 font-semibold text-[var(--accent-on)]"
			>
				Load / replace
			</button>
			<button
				type="button"
				onclick={() => (colors = [...colors, ...parseGlsl(sourceText, loadSpace)])}
				class="cursor-pointer rounded-md border border-[var(--border-strong)] bg-[var(--surface-solid)] px-3.5 py-1.5 text-[var(--ink)]"
			>
				Append
			</button>
		</div>
	</section>

	<section class="swiss-frame rounded-xl p-5">
		<div class="mb-3 flex flex-wrap items-center justify-between gap-3 text-xs">
			<label class="flex items-center gap-2 text-[var(--ink-secondary)]">
				<span>RGB range</span>
				<select bind:value={rgbRange} class="rounded-md border border-[var(--border)] bg-[var(--surface-solid)] px-2.5 py-1.5 text-[var(--ink)]">
					<option value="1">-0.25 … 1</option>
					<option value="2">-0.5 … 2 (HDR)</option>
				</select>
			</label>
			<button
				type="button"
				onclick={() =>
					(colors = [...colors, { id: nextId++, name: `COLOR_${colors.length + 1}`, v: [0.5, 0.5, 0.5], sp: loadSpace }])}
				class="inline-flex cursor-pointer items-center gap-1 rounded-md border border-[var(--border-strong)] bg-[var(--surface-solid)] px-3 py-1.5 font-[var(--font-mono)] text-[var(--ink)] hover:border-[var(--accent-border)]"
			>
				<Plus size={12} /> Add color
			</button>
		</div>

		<div class="mb-4 h-11 rounded-lg border border-[var(--border)]" style="background: {gradientBg};"></div>

		<div class="divide-y divide-[var(--border)]">
			{#each colors as color, idx (color.id)}
				{@const h = toHex(color)}
				{@const labels = color.sp === 'oklab' ? ['L', 'a', 'b'] : ['R', 'G', 'B']}
				<div class="grid gap-3 py-3.5 sm:grid-cols-[170px_1fr_auto] sm:items-center">
					<div class="flex items-center gap-2.5">
						<input
							type="color"
							value={h}
							oninput={(e) => {
								const nextHex = (e.currentTarget as HTMLInputElement).value;
								colors[idx].v = fromHex(nextHex, color.sp);
							}}
							class="h-9 w-9 cursor-pointer rounded border border-[var(--border)] bg-transparent p-0"
						/>
						<div class="min-w-0">
							<input
								bind:value={colors[idx].name}
								class="w-28 bg-transparent font-[var(--font-mono)] text-xs font-semibold text-[var(--ink)] focus:outline-none"
							/>
							<div class="flex items-center gap-1.5 font-[var(--font-mono)] text-[10px] text-[var(--ink-muted)]">
								<span>{h}</span>
								{#if isOutOfGamut(color)}
									<span class="text-[var(--warm)]">OOG</span>
								{/if}
							</div>
						</div>
					</div>

					<div class="grid gap-2 sm:grid-cols-3">
						{#each [0, 1, 2] as ch}
							{@const min = color.sp === 'oklab' ? (ch === 0 ? 0 : -0.4) : rgbBounds[0]}
							{@const max = color.sp === 'oklab' ? (ch === 0 ? 1 : 0.4) : rgbBounds[1]}
							<label class="flex flex-col gap-1 text-[10px] font-[var(--font-mono)] text-[var(--ink-muted)]">
								<span class="flex justify-between">
									<span>{labels[ch]}</span>
									<span class="tabular text-[var(--ink-secondary)]">{color.v[ch].toFixed(3)}</span>
								</span>
								<input
									type="range"
									{min}
									{max}
									step="0.002"
									bind:value={colors[idx].v[ch]}
									class="accent-[var(--accent)]"
								/>
							</label>
						{/each}
					</div>

					<div class="flex items-center gap-2">
						<select
							bind:value={colors[idx].sp}
							class="rounded-md border border-[var(--border)] bg-[var(--surface-solid)] px-2 py-1 font-[var(--font-mono)] text-[10px] text-[var(--ink-secondary)]"
						>
							<option value="oklab">OKLab</option>
							<option value="linear">linear</option>
							<option value="srgb">sRGB</option>
						</select>
						<button
							type="button"
							onclick={() => (colors = colors.filter((c) => c.id !== color.id))}
							class="cursor-pointer rounded-md border border-[var(--border)] p-1.5 text-[var(--ink-muted)] hover:text-rose-400"
							aria-label="Remove color"
						>
							<Trash2 size={13} />
						</button>
					</div>
				</div>
			{/each}
		</div>
	</section>

	<section class="swiss-frame rounded-xl p-5">
		<div class="mb-3 flex flex-wrap items-center gap-3 text-xs">
			<select bind:value={formatMode} class="rounded-md border border-[var(--border)] bg-[var(--surface-solid)] px-2.5 py-1.5 text-[var(--ink)]">
				<option value="aligned">Aligned one-liners</option>
				<option value="multi">Multi-line</option>
			</select>
			<select bind:value={decimals} class="rounded-md border border-[var(--border)] bg-[var(--surface-solid)] px-2.5 py-1.5 text-[var(--ink)]">
				<option value={3}>3 decimals</option>
				<option value={4}>4 decimals</option>
				<option value={6}>6 decimals</option>
			</select>
			<select bind:value={floatSuffix} class="rounded-md border border-[var(--border)] bg-[var(--surface-solid)] px-2.5 py-1.5 text-[var(--ink)]">
				<option value="">No suffix</option>
				<option value="f">Suffix f</option>
			</select>
			<button
				type="button"
				onclick={copyOutput}
				class="ml-auto inline-flex cursor-pointer items-center gap-1.5 rounded-md bg-[var(--accent)] px-4 py-1.5 font-semibold text-[var(--accent-on)]"
			>
				{#if copied}
					<Check size={13} /> Copied
				{:else}
					<Copy size={13} /> Copy GLSL
				{/if}
			</button>
		</div>
		<textarea
			readonly
			value={glslOutput}
			rows="6"
			class="w-full resize-y rounded-lg border border-[var(--border)] bg-[var(--bg-elevated)] p-3 font-[var(--font-mono)] text-xs leading-relaxed text-[var(--accent)] focus:outline-none"
		></textarea>
	</section>
</div>
