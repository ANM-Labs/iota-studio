<script lang="ts">
	import { onMount } from 'svelte';
	import { Pause, Play, Zap } from 'lucide-svelte';

	let canvasEl = $state<HTMLCanvasElement | null>(null);
	let running = $state(true);
	let boostEnergy = 0;
	let drawNow: ((dt: number) => void) | null = null;

	function triggerBeat() {
		boostEnergy = 1.0;
		if (!running && drawNow) drawNow(0.016);
	}

	onMount(() => {
		const canvas = canvasEl;
		if (!canvas) return;
		const ctx = canvas.getContext('2d');
		if (!ctx) return;

		if (window.matchMedia('(prefers-reduced-motion: reduce)').matches) {
			running = false;
		}

		let time = 0;
		const bars = 72;
		const smooth = new Float32Array(bars);
		const particles = Array.from({ length: 42 }, () => ({
			angle: Math.random() * Math.PI * 2,
			radius: 0.28 + Math.random() * 0.42,
			speed: 0.08 + Math.random() * 0.22,
			size: 1 + Math.random() * 2.2,
			alpha: 0.25 + Math.random() * 0.55
		}));

		const resize = () => {
			const dpr = Math.min(window.devicePixelRatio || 1, 2);
			const rect = canvas.getBoundingClientRect();
			const w = Math.max(320, Math.round(rect.width * dpr));
			const h = Math.max(200, Math.round(rect.height * dpr));
			if (canvas.width !== w || canvas.height !== h) {
				canvas.width = w;
				canvas.height = h;
			}
		};

		const drawFrame = (dt: number) => {
			resize();
			const w = canvas.width;
			const h = canvas.height;
			const cx = w * 0.5;
			const cy = h * 0.48;
			const baseR = Math.min(w, h) * 0.22;

			time += dt;
			boostEnergy *= Math.exp(-dt * 3.8);
			const beat = Math.pow(Math.max(0, Math.sin(time * 3.8)), 6) * 0.55 + boostEnergy * 0.85;

			ctx.fillStyle = '#07090e';
			ctx.fillRect(0, 0, w, h);

			const bgGrad = ctx.createRadialGradient(cx, cy, baseR * 0.2, cx, cy, baseR * 2.5);
			bgGrad.addColorStop(0, `rgba(103, 232, 249, ${(0.17 + beat * 0.14).toFixed(3)})`);
			bgGrad.addColorStop(0.45, `rgba(140, 200, 255, ${(0.09 + beat * 0.08).toFixed(3)})`);
			bgGrad.addColorStop(1, 'rgba(7, 9, 14, 0)');
			ctx.fillStyle = bgGrad;
			ctx.fillRect(0, 0, w, h);

			for (const pt of particles) {
				pt.angle += pt.speed * dt * (1 + beat * 1.4);
				const pr = Math.min(w, h) * pt.radius * (1 + beat * 0.06);
				const px = cx + Math.cos(pt.angle) * pr * 1.25;
				const py = cy + Math.sin(pt.angle) * pr * 0.85;
				ctx.fillStyle = `rgba(125, 211, 252, ${(pt.alpha * (0.65 + beat * 0.35)).toFixed(3)})`;
				ctx.beginPath();
				ctx.arc(px, py, pt.size * (w / 640), 0, Math.PI * 2);
				ctx.fill();
			}

			for (let i = 0; i < bars; i++) {
				const norm = i < bars / 2 ? i / (bars / 2) : (bars - 1 - i) / (bars / 2);
				const bass = Math.exp(-norm * 4.5) * (0.45 + beat * 0.9);
				const mid = Math.sin(norm * 10 - time * 5.2) * 0.22 + 0.24;
				const highs = Math.cos(norm * 24 + time * 9.5) * 0.12 + 0.14;
				const target = Math.max(0.06, bass + mid * 0.7 + highs * 0.5);
				smooth[i] += (target - smooth[i]) * Math.min(1, dt * 16);
			}

			const rPulse = baseR * (1 + beat * 0.075);

			ctx.save();
			ctx.translate(cx, cy);
			for (let b = 0; b < bars; b++) {
				const a = (b / bars) * Math.PI * 2 - Math.PI * 0.5;
				const barLen = smooth[b] * baseR * 0.72;
				const hue = 186 + (b / bars) * 90;
				ctx.strokeStyle = `hsla(${hue.toFixed(0)}, 90%, 68%, 0.9)`;
				ctx.lineWidth = Math.max(2, w * 0.0045);
				ctx.lineCap = 'round';
				ctx.beginPath();
				ctx.moveTo(Math.cos(a) * rPulse, Math.sin(a) * rPulse);
				ctx.lineTo(Math.cos(a) * (rPulse + barLen), Math.sin(a) * (rPulse + barLen));
				ctx.stroke();
			}

			ctx.strokeStyle = 'rgba(186, 230, 253, 0.85)';
			ctx.lineWidth = Math.max(1.5, w * 0.003);
			ctx.beginPath();
			ctx.arc(0, 0, rPulse * 0.92, 0, Math.PI * 2);
			ctx.stroke();

			ctx.fillStyle = '#f4f4f6';
			ctx.font = `700 ${Math.round(baseR * 0.42)}px "Bricolage Grotesque", system-ui, sans-serif`;
			ctx.textAlign = 'center';
			ctx.textBaseline = 'middle';
			ctx.fillText('IOTA', 0, -baseR * 0.04);
			ctx.fillStyle = 'rgba(103, 232, 249, 0.9)';
			ctx.font = `500 ${Math.round(baseR * 0.14)}px "JetBrains Mono", ui-monospace, monospace`;
			ctx.fillText('STUDIO', 0, baseR * 0.25);
			ctx.restore();
		};

		drawNow = drawFrame;
		let lastTs = performance.now();
		let raf = 0;
		drawFrame(0.016);

		const loop = (ts: number) => {
			raf = requestAnimationFrame(loop);
			const dt = Math.min(0.05, (ts - lastTs) / 1000);
			lastTs = ts;
			if (running) drawFrame(dt);
		};
		raf = requestAnimationFrame(loop);

		return () => cancelAnimationFrame(raf);
	});
</script>

<div class="swiss-frame overflow-hidden rounded-xl">
	<div class="flex items-center justify-between border-b border-[var(--border)] bg-[var(--bg-elevated)] px-4 py-2.5">
		<div class="flex items-center gap-2 font-[var(--font-mono)] text-[11px] text-[var(--ink-muted)]">
			<span class="h-2 w-2 rounded-full bg-[var(--accent)]"></span>
			<span class="truncate">Viewport · 1920×1080 HDR16F · OpenGL 4.5</span>
		</div>
		<div class="flex items-center gap-1.5">
			<button
				type="button"
				onclick={triggerBeat}
				class="inline-flex cursor-pointer items-center gap-1 rounded border border-[var(--accent-border)] bg-[var(--accent-soft)] px-2 py-1 font-[var(--font-mono)] text-[10px] font-medium text-[var(--accent)] transition-opacity hover:opacity-90"
			>
				<Zap size={10} />
				Beat Drop
			</button>
			<button
				type="button"
				onclick={() => (running = !running)}
				class="inline-flex cursor-pointer items-center gap-1 rounded border border-[var(--border)] bg-[var(--surface-solid)] px-2 py-1 font-[var(--font-mono)] text-[10px] text-[var(--ink-secondary)] hover:text-[var(--ink)]"
			>
				{#if running}
					<Pause size={10} />
					Pause
				{:else}
					<Play size={10} />
					Play
				{/if}
			</button>
		</div>
	</div>

	<div class="relative aspect-[16/10] w-full bg-[#07090e]">
		<canvas bind:this={canvasEl} class="block h-full w-full"></canvas>
		<div class="pointer-events-none absolute inset-x-0 bottom-0 flex flex-wrap items-center justify-between gap-2 bg-gradient-to-t from-[#07090e]/90 via-[#07090e]/40 to-transparent px-4 py-2.5 font-[var(--font-mono)] text-[10px] text-slate-400">
			<span>DSP: Spectrum2 + SoundKeys (R1/R2/R3)</span>
			<span>Bloom: Jimenez 6-Mip · ACES</span>
		</div>
	</div>
</div>
