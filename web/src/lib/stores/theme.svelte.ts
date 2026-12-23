export type ThemeMode = 'dark' | 'light';

class ThemeStore {
	mode = $state<ThemeMode>('dark');
	shaderEnabled = $state(true);
	paletteOpen = $state(false);

	accentRgb = $derived<[number, number, number]>(
		this.mode === 'dark' ? [103, 232, 249] : [14, 116, 144]
	);

	init() {
		if (typeof window === 'undefined') return;
		try {
			const stored = localStorage.getItem('iota-theme');
			if (stored === 'light' || stored === 'dark') this.mode = stored;

			const storedShader = localStorage.getItem('iota-shader');
			if (storedShader === 'false') {
				this.shaderEnabled = false;
			} else if (window.matchMedia('(prefers-reduced-motion: reduce)').matches) {
				this.shaderEnabled = false;
			}
		} catch {
			// ignore storage errors
		}
		this.applyToDom();
	}

	applyToDom() {
		if (typeof document === 'undefined') return;
		document.documentElement.setAttribute('data-theme', this.mode);
		const metaTheme = document.querySelector('meta[name="theme-color"]');
		if (metaTheme) {
			metaTheme.setAttribute('content', this.mode === 'dark' ? '#09090b' : '#f6f5f1');
		}
	}

	toggleMode() {
		this.mode = this.mode === 'dark' ? 'light' : 'dark';
		try {
			localStorage.setItem('iota-theme', this.mode);
		} catch {
			// ignore
		}
		this.applyToDom();
	}

	toggleShader() {
		this.shaderEnabled = !this.shaderEnabled;
		try {
			localStorage.setItem('iota-shader', String(this.shaderEnabled));
		} catch {
			// ignore
		}
	}
}

export const theme = new ThemeStore();
