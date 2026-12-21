<script lang="ts">
	import { base } from '$app/paths';
	import { onMount } from 'svelte';
	import Seo from '$lib/components/Seo.svelte';
	import { SITE } from '$lib/data/site';

	let canvasEl = $state<HTMLCanvasElement | null>(null);
	let showLoader = $state(true);
	let loaderOpacity = $state(true);
	let loaderSubtitle = $state('Initializing WebAssembly + WebGL2 runtime…');
	let loaderStatus = $state('Downloading engine…');
	let loaderPercent = $state(20);
	let loaderError = $state<string | null>(null);
	let isDragging = $state(false);

	function showError(msg: string) {
		loaderError = msg;
		loaderSubtitle = 'Unable to start Web Studio';
		loaderStatus = 'Error';
		loaderPercent = 100;
	}

	onMount(() => {
		const canvas = canvasEl;
		if (!canvas) return;
		const studioBaseUrl = `${base}/studio/`;

		const w = window as unknown as Record<string, unknown> & {
			AudioContext?: typeof AudioContext;
			webkitAudioContext?: typeof AudioContext;
			__iotaAudioContexts?: AudioContext[];
			__iotaAudioPatched?: boolean;
			Module?: Record<string, unknown>;
			FS?: {
				mkdirTree: (p: string) => void;
				mount: (fs: unknown, opts: Record<string, unknown>, p: string) => void;
				syncfs: (populate: boolean, cb: (err?: unknown) => void) => void;
				writeFile: (p: string, data: Uint8Array) => void;
			};
			IDBFS?: unknown;
			HEAPF32?: Float32Array;
			_malloc?: (size: number) => number;
			_free?: (ptr: number) => void;
			addRunDependency?: (id: string) => void;
			removeRunDependency?: (id: string) => void;
		};

		const onContextMenu = (e: Event) => e.preventDefault();
		canvas.addEventListener('contextmenu', onContextMenu);

		const glCheck = canvas.getContext('webgl2', { alpha: false, antialias: false });
		if (!glCheck) {
			showError(
				'WebGL2 is disabled or unavailable in this browser/GPU context. Please enable hardware acceleration or use the desktop Iota Studio release.'
			);
			return () => canvas.removeEventListener('contextmenu', onContextMenu);
		}

		w.__iotaAudioContexts = w.__iotaAudioContexts || [];
		const OrigAudioCtx = w.AudioContext || w.webkitAudioContext;
		if (OrigAudioCtx && !w.__iotaAudioPatched) {
			w.__iotaAudioPatched = true;
			const PatchedAudioCtx = function (opts?: AudioContextOptions) {
				const ctx = opts ? new OrigAudioCtx(opts) : new OrigAudioCtx();
				w.__iotaAudioContexts?.push(ctx);
				return ctx;
			} as unknown as typeof AudioContext;
			PatchedAudioCtx.prototype = OrigAudioCtx.prototype;
			if (w.AudioContext) w.AudioContext = PatchedAudioCtx;
			if (w.webkitAudioContext) w.webkitAudioContext = PatchedAudioCtx;
		}

		const resumeAudioOnGesture = () => {
			for (const ctx of w.__iotaAudioContexts ?? []) {
				if (ctx && ctx.state === 'suspended') {
					try {
						void ctx.resume();
					} catch {
						// ignore
					}
				}
			}
		};
		window.addEventListener('pointerdown', resumeAudioOnGesture, { passive: true });
		window.addEventListener('keydown', resumeAudioOnGesture, { passive: true });

		let idbfsMounted = false;
		const moduleObj: Record<string, unknown> = {
			canvas,
			locateFile: (path: string) => `${studioBaseUrl}${path}`,
			preRun: [
				() => {
					try {
						if (w.FS && w.IDBFS) {
							w.FS.mkdirTree('/persist');
							w.FS.mount(w.IDBFS, {}, '/persist');
							idbfsMounted = true;
							w.addRunDependency?.('idbfs');
							w.FS.syncfs(true, (err) => {
								if (err) console.warn('[IotaStudio] IDBFS load warning:', err);
								w.removeRunDependency?.('idbfs');
							});
						}
					} catch (e) {
						console.warn('[IotaStudio] Persistent storage unavailable:', e);
					}
				}
			],
			setStatus: (text: string) => {
				if (!text) {
					loaderPercent = 100;
					loaderStatus = 'Ready';
					return;
				}
				loaderStatus = text;
				const m = text.match(/([^(]+)\((\d+(?:\.\d+)?)\/(\d+)\)/);
				if (m) {
					loaderPercent = Math.min(100, Math.round((parseFloat(m[2]) / parseFloat(m[3])) * 100));
				}
			},
			onRuntimeInitialized: () => {
				loaderOpacity = false;
				setTimeout(() => {
					showLoader = false;
				}, 350);
				canvas.focus();

				try {
					const params = new URLSearchParams(window.location.search || '');
					const rawTpl = params.get('template');
					if (!rawTpl) return;

					let fetchUrl = '';
					let safeName = 'community_template.iota';
					if (/^templates\/[a-zA-Z0-9._-]+\.iota$/.test(rawTpl)) {
						fetchUrl = `${studioBaseUrl}${rawTpl}`;
						safeName = rawTpl.slice('templates/'.length);
					} else if (
						/^https:\/\/(?:vorlie\.github\.io|raw\.githubusercontent\.com)\/vorlie\/iota-studio-templates\/[^\s"'<>]+\.iota$/.test(
							rawTpl
						) &&
						!rawTpl.includes('..')
					) {
						fetchUrl = rawTpl;
						const parts = rawTpl.split('/');
						const last = parts[parts.length - 1]?.replace(/[^a-zA-Z0-9._-]/g, '_');
						if (last) safeName = last;
					}

					if (fetchUrl) {
						fetch(fetchUrl)
							.then((resp) => {
								if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
								return resp.arrayBuffer();
							})
							.then((buf) => {
								if (buf.byteLength > 12 * 1024 * 1024) {
									throw new Error('Template exceeds 12 MiB limit');
								}
								w.FS?.mkdirTree('/uploads');
								const vpath = `/uploads/${safeName}`;
								w.FS?.writeFile(vpath, new Uint8Array(buf));
								const ccall = moduleObj.ccall as
									| ((name: string, ret: null, types: string[], args: unknown[]) => void)
									| undefined;
								ccall?.('iota_web_on_file_dropped', null, ['string'], [vpath]);
							})
							.catch((err) => {
								console.warn('[IotaStudio] Failed loading ?template= archive:', err);
							});
					}
				} catch (err) {
					console.warn('[IotaStudio] Template query handling error:', err);
				}
			},
			onAbort: (what: unknown) => {
				showError(`WebAssembly runtime aborted: ${String(what || 'unknown error')}`);
			},
			printErr: (text: string) => {
				console.error('[IotaStudio]', text);
			}
		};
		w.Module = moduleObj;

		let dragDepth = 0;
		const audioExts = new Set(['mp3', 'wav', 'flac', 'ogg', 'm4a', 'aac', 'opus']);

		const onDragEnter = (e: DragEvent) => {
			e.preventDefault();
			dragDepth++;
			isDragging = true;
		};
		const onDragOver = (e: DragEvent) => e.preventDefault();
		const onDragLeave = (e: DragEvent) => {
			e.preventDefault();
			dragDepth = Math.max(0, dragDepth - 1);
			if (dragDepth === 0) isDragging = false;
		};
		const onDrop = async (e: DragEvent) => {
			e.preventDefault();
			dragDepth = 0;
			isDragging = false;
			const ccall = moduleObj.ccall as
				| ((name: string, ret: null, types: string[], args: unknown[]) => void)
				| undefined;
			if (!ccall) return;

			const files = Array.from(e.dataTransfer?.files ?? []);
			for (const file of files) {
				const dot = file.name.lastIndexOf('.');
				const ext = dot >= 0 ? file.name.slice(dot + 1).toLowerCase() : '';
				try {
					const buf = await file.arrayBuffer();
					if (audioExts.has(ext) && OrigAudioCtx && w._malloc && w._free && w.HEAPF32) {
						let decodeCtx: AudioContext | null = null;
						try {
							decodeCtx = new OrigAudioCtx();
							const audioBuf = await decodeCtx.decodeAudioData(buf.slice(0));
							const frames = audioBuf.length | 0;
							const sr = Math.max(8000, Math.round(audioBuf.sampleRate || 44100));
							const ch0 = audioBuf.getChannelData(0);
							const ch1 = audioBuf.numberOfChannels > 1 ? audioBuf.getChannelData(1) : ch0;
							const ptr = w._malloc(frames * 2 * 4);
							if (ptr) {
								const baseIdx = ptr >> 2;
								for (let i = 0; i < frames; i++) {
									w.HEAPF32[baseIdx + i * 2] = ch0[i];
									w.HEAPF32[baseIdx + i * 2 + 1] = ch1[i];
								}
								ccall(
									'iota_web_on_dropped_audio_decoded',
									null,
									['string', 'number', 'number', 'number'],
									[file.name, sr, ptr, frames]
								);
								w._free(ptr);
								continue;
							}
						} catch {
							// Fall through to VFS drop
						} finally {
							try {
								await decodeCtx?.close();
							} catch {
								// ignore
							}
						}
					}

					w.FS?.mkdirTree('/uploads');
					const safe = file.name.replace(/[\\/]/g, '_').replace(/\.\.+/g, '_') || 'dropped';
					const vpath = `/uploads/${safe}`;
					w.FS?.writeFile(vpath, new Uint8Array(buf));
					ccall('iota_web_on_file_dropped', null, ['string'], [vpath]);
				} catch (err) {
					ccall('iota_web_on_drop_error', null, ['string'], [String(err)]);
				}
			}
		};

		const onBeforeUnload = () => {
			if (idbfsMounted && w.FS) {
				try {
					w.FS.syncfs(false, () => {});
				} catch {
					// ignore
				}
			}
		};

		window.addEventListener('dragenter', onDragEnter);
		window.addEventListener('dragover', onDragOver);
		window.addEventListener('dragleave', onDragLeave);
		window.addEventListener('drop', onDrop);
		window.addEventListener('beforeunload', onBeforeUnload);

		const script = document.createElement('script');
		script.src = `${studioBaseUrl}iota_studio.js`;
		script.async = true;
		script.onerror = () => {
			showError(
				'Could not load iota_studio.js. If testing locally, build the WebAssembly target first or visit the Download page.'
			);
		};
		document.body.appendChild(script);

		return () => {
			canvas.removeEventListener('contextmenu', onContextMenu);
			window.removeEventListener('pointerdown', resumeAudioOnGesture);
			window.removeEventListener('keydown', resumeAudioOnGesture);
			window.removeEventListener('dragenter', onDragEnter);
			window.removeEventListener('dragover', onDragOver);
			window.removeEventListener('dragleave', onDragLeave);
			window.removeEventListener('drop', onDrop);
			window.removeEventListener('beforeunload', onBeforeUnload);
			script.remove();
		};
	});
</script>

<Seo
	title="Web Studio — {SITE.name}"
	description="Run the full Iota Studio C++20 / OpenGL audio-reactive visualizer editor directly in your browser via WebAssembly and WebGL2."
/>

<div class="fixed inset-0 overflow-hidden bg-[#09090b] text-[#f4f4f6]">
	<canvas bind:this={canvasEl} id="canvas" tabindex="0" class="block h-screen w-screen outline-none"></canvas>

	{#if showLoader}
		<div
			class="fixed inset-0 z-50 flex items-center justify-center bg-[#09090b]/95 px-6 backdrop-blur-sm transition-opacity duration-300 {loaderOpacity
				? 'opacity-100'
				: 'pointer-events-none opacity-0'}"
		>
			<div class="w-full max-w-md rounded-2xl border border-white/10 bg-[#111114] p-7 text-center shadow-2xl">
				<img
					src="{base}/icon.png"
					alt="Iota Studio icon"
					width="56"
					height="56"
					class="mx-auto h-14 w-14 rounded-2xl border border-white/15"
				/>
				<h1 class="mt-4 font-[var(--font-display)] text-xl font-bold text-white">
					Iota Studio · Web Edition
				</h1>
				<p class="mt-1.5 text-xs text-slate-400">{loaderSubtitle}</p>

				<div class="mt-5 h-1.5 w-full overflow-hidden rounded-full bg-white/10">
					<div
						class="h-full rounded-full bg-cyan-300 transition-all duration-150"
						style="width: {loaderPercent}%"
					></div>
				</div>
				<div class="mt-2 font-[var(--font-mono)] text-[11px] text-cyan-300">{loaderStatus}</div>

				{#if loaderError}
					<div class="mt-4 rounded-xl border border-rose-500/40 bg-rose-500/10 p-3 text-left text-xs text-rose-200">
						{loaderError}
					</div>
				{/if}

				<div class="mt-6 flex items-center justify-center gap-3 font-[var(--font-mono)] text-[11px] text-slate-400">
					<a href="{base}/" class="hover:text-white">← Back to site</a>
					<span>·</span>
					<a href="{base}/download/" class="text-cyan-300 hover:underline">Desktop app (MP4 export)</a>
				</div>
			</div>
		</div>
	{/if}

	{#if isDragging}
		<div class="pointer-events-none fixed inset-4 z-40 flex items-center justify-center rounded-2xl border-2 border-dashed border-cyan-300/75 bg-cyan-950/55 backdrop-blur-sm">
			<div class="rounded-xl border border-cyan-300/30 bg-[#09090b]/90 px-6 py-4 text-center shadow-xl">
				<div class="text-sm font-semibold text-white">Drop file into Iota Studio</div>
				<div class="mt-1 text-xs text-cyan-200">
					Projects (.iota / .viz / .json), Audio (MP3/WAV/FLAC/OGG/M4A/Opus), Images, Fonts, or GLSL Shaders
				</div>
			</div>
		</div>
	{/if}
</div>
