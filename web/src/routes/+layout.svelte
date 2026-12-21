<script lang="ts">
	import '../app.css';
	import { onMount } from 'svelte';
	import { onNavigate } from '$app/navigation';
	import { page } from '$app/state';
	import Lenis from 'lenis';
	import AmbientShader from '$lib/components/AmbientShader.svelte';
	import CommandPalette from '$lib/components/CommandPalette.svelte';
	import Footer from '$lib/components/Footer.svelte';
	import Header from '$lib/components/Header.svelte';
	import { theme } from '$lib/stores/theme.svelte';

	let { children } = $props();

	const isStudio = $derived(page.url.pathname.includes('/studio'));

	onNavigate((navigation) => {
		if (!document.startViewTransition) return;
		if (window.matchMedia('(prefers-reduced-motion: reduce)').matches) return;
		if (navigation.to?.url.pathname.includes('/studio')) return;

		return new Promise((resolve) => {
			document.startViewTransition(async () => {
				resolve();
				await navigation.complete;
			});
		});
	});

	onMount(() => {
		theme.init();

		let lenis: Lenis | null = null;
		let rafId = 0;

		if (!isStudio && !window.matchMedia('(prefers-reduced-motion: reduce)').matches) {
			lenis = new Lenis({
				duration: 1.05,
				easing: (t) => Math.min(1, 1.001 - Math.pow(2, -10 * t)),
				smoothWheel: true
			});

			const raf = (time: number) => {
				lenis?.raf(time);
				rafId = requestAnimationFrame(raf);
			};
			rafId = requestAnimationFrame(raf);
		}

		return () => {
			cancelAnimationFrame(rafId);
			lenis?.destroy();
		};
	});
</script>

{#if isStudio}
	{@render children()}
{:else}
	<AmbientShader />

	<div class="relative z-10 flex min-h-svh flex-col">
		<Header />

		<main class="mx-auto w-full max-w-[1220px] flex-1 px-4 pt-8 pb-8 sm:px-6 sm:pt-12">
			{@render children()}
		</main>

		<Footer />
	</div>

	<CommandPalette />
{/if}
