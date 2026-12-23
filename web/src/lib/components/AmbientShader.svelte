<script lang="ts">
	import { onMount } from 'svelte';
	import { theme } from '$lib/stores/theme.svelte';

	let canvasEl = $state<HTMLCanvasElement | null>(null);

	const VERT = `#version 300 es
		in vec2 a_pos;
		void main() { gl_Position = vec4(a_pos, 0.0, 1.0); }
	`;

	const FRAG = `#version 300 es
		precision mediump float;
		out vec4 fragColor;

		uniform vec2 u_resolution;
		uniform vec2 u_mouse;
		uniform float u_time;
		uniform vec3 u_accent;
		uniform float u_isLight;

		float hash(vec2 p) {
			return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
		}

		float noise(vec2 p) {
			vec2 i = floor(p);
			vec2 f = fract(p);
			vec2 u = f * f * (3.0 - 2.0 * f);
			return mix(
				mix(hash(i + vec2(0.0, 0.0)), hash(i + vec2(1.0, 0.0)), u.x),
				mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), u.x),
				u.y
			);
		}

		float fbm(vec2 p) {
			float v = 0.0;
			float a = 0.5;
			mat2 rot = mat2(0.8, 0.6, -0.6, 0.8);
			for (int i = 0; i < 4; i++) {
				v += a * noise(p);
				p = rot * p * 2.02;
				a *= 0.5;
			}
			return v;
		}

		void main() {
			vec2 uv = gl_FragCoord.xy / u_resolution.xy;
			vec2 aspect = vec2(u_resolution.x / max(u_resolution.y, 1.0), 1.0);
			vec2 p = (uv - 0.5) * aspect * 2.1;
			vec2 m = (u_mouse - 0.5) * aspect * 2.1;

			float t = u_time * 0.075;
			vec2 q = vec2(fbm(p + vec2(0.0, t)), fbm(p + vec2(5.2, -t * 0.8)));
			float field = fbm(p + 1.35 * q + m * 0.14);

			float lines = abs(fract(field * 6.5) - 0.5);
			float contour = smoothstep(0.055, 0.0, lines);

			float ptrDist = length(p - m * 0.55);
			float aura = exp(-ptrDist * ptrDist * 1.15);
			float topWash = exp(-length((uv - vec2(0.5, 0.05)) * vec2(1.1, 2.2)) * 1.5);
			float grain = (hash(gl_FragCoord.xy + fract(u_time)) - 0.5) * 0.025;

			vec3 bg = mix(vec3(0.035, 0.035, 0.043), vec3(0.965, 0.961, 0.945), u_isLight);
			float strength = mix(0.22, 0.12, u_isLight);
			float lineStrength = mix(0.08, 0.06, u_isLight);

			vec3 col = bg;
			col = mix(col, u_accent, clamp((aura * 0.55 + topWash * 0.65) * strength, 0.0, 0.42));
			col = mix(col, u_accent, clamp(contour * lineStrength * (0.45 + 0.55 * aura), 0.0, 0.25));
			col += grain;

			fragColor = vec4(col, 1.0);
		}
	`;

	onMount(() => {
		const canvas = canvasEl;
		if (!canvas) return;
		const gl = canvas.getContext('webgl2', { antialias: false, alpha: false, depth: false });
		if (!gl) return;

		const compile = (type: number, source: string) => {
			const shader = gl.createShader(type);
			if (!shader) return null;
			gl.shaderSource(shader, source);
			gl.compileShader(shader);
			if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
				gl.deleteShader(shader);
				return null;
			}
			return shader;
		};

		const vs = compile(gl.VERTEX_SHADER, VERT);
		const fs = compile(gl.FRAGMENT_SHADER, FRAG);
		if (!vs || !fs) return;

		const program = gl.createProgram();
		if (!program) return;
		gl.attachShader(program, vs);
		gl.attachShader(program, fs);
		gl.linkProgram(program);
		if (!gl.getProgramParameter(program, gl.LINK_STATUS)) return;

		const buffer = gl.createBuffer();
		gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
		gl.bufferData(
			gl.ARRAY_BUFFER,
			new Float32Array([-1, -1, 1, -1, -1, 1, -1, 1, 1, -1, 1, 1]),
			gl.STATIC_DRAW
		);

		const aPos = gl.getAttribLocation(program, 'a_pos');
		gl.enableVertexAttribArray(aPos);
		gl.vertexAttribPointer(aPos, 2, gl.FLOAT, false, 0, 0);

		const uRes = gl.getUniformLocation(program, 'u_resolution');
		const uMouse = gl.getUniformLocation(program, 'u_mouse');
		const uTime = gl.getUniformLocation(program, 'u_time');
		const uAccent = gl.getUniformLocation(program, 'u_accent');
		const uIsLight = gl.getUniformLocation(program, 'u_isLight');

		let targetX = 0.5;
		let targetY = 0.72;
		let curX = targetX;
		let curY = targetY;
		let curR = theme.accentRgb[0] / 255;
		let curG = theme.accentRgb[1] / 255;
		let curB = theme.accentRgb[2] / 255;
		let raf = 0;
		let hidden = document.hidden;
		const start = performance.now();

		const resize = () => {
			const dpr = Math.min(window.devicePixelRatio || 1, 1.5);
			const w = Math.max(1, Math.floor(window.innerWidth * dpr * 0.75));
			const h = Math.max(1, Math.floor(window.innerHeight * dpr * 0.75));
			canvas.width = w;
			canvas.height = h;
			gl.viewport(0, 0, w, h);
		};

		const onMove = (e: PointerEvent) => {
			targetX = e.clientX / Math.max(window.innerWidth, 1);
			targetY = 1 - e.clientY / Math.max(window.innerHeight, 1);
		};

		const onVisibility = () => {
			hidden = document.hidden;
		};

		resize();
		window.addEventListener('resize', resize, { passive: true });
		window.addEventListener('pointermove', onMove, { passive: true });
		document.addEventListener('visibilitychange', onVisibility);

		const render = (now: number) => {
			raf = requestAnimationFrame(render);
			if (hidden || !theme.shaderEnabled) return;

			curX += (targetX - curX) * 0.045;
			curY += (targetY - curY) * 0.045;

			const [tr, tg, tb] = theme.accentRgb;
			curR += (tr / 255 - curR) * 0.05;
			curG += (tg / 255 - curG) * 0.05;
			curB += (tb / 255 - curB) * 0.05;

			gl.useProgram(program);
			gl.uniform2f(uRes, canvas.width, canvas.height);
			gl.uniform2f(uMouse, curX, curY);
			gl.uniform1f(uTime, (now - start) * 0.001);
			gl.uniform3f(uAccent, curR, curG, curB);
			gl.uniform1f(uIsLight, theme.mode === 'light' ? 1.0 : 0.0);
			gl.drawArrays(gl.TRIANGLES, 0, 6);
		};

		raf = requestAnimationFrame(render);

		return () => {
			cancelAnimationFrame(raf);
			window.removeEventListener('resize', resize);
			window.removeEventListener('pointermove', onMove);
			document.removeEventListener('visibilitychange', onVisibility);
			gl.deleteBuffer(buffer);
			gl.deleteProgram(program);
			gl.deleteShader(vs);
			gl.deleteShader(fs);
		};
	});
</script>

<canvas
	bind:this={canvasEl}
	aria-hidden="true"
	class="pointer-events-none fixed inset-0 z-0 h-full w-full transition-opacity duration-500 {theme.shaderEnabled
		? 'opacity-100'
		: 'opacity-0'}"
></canvas>
<div aria-hidden="true" class="grid-hairline pointer-events-none fixed inset-0 z-0 opacity-60"></div>
