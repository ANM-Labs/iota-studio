<script lang="ts">
	import { SITE } from '$lib/data/site';
	import { theme } from '$lib/stores/theme.svelte';
</script>

<footer class="relative z-10 mt-20 border-t border-[var(--border)] bg-[var(--header-bg)] backdrop-blur-md">
	<div
		class="mx-auto flex max-w-[1220px] flex-col items-start justify-between gap-4 px-4 py-6 sm:flex-row sm:items-center sm:px-6"
	>
		<div class="flex flex-wrap items-center gap-x-3 gap-y-1 font-[var(--font-mono)] text-[11px] text-[var(--ink-muted)]">
			<span class="text-[var(--ink-secondary)]">{SITE.repoOwner} / {SITE.name}</span>
			<span>·</span>
			<span>GPL-3.0-or-later</span>
			<span>·</span>
			<span>C++20 · OpenGL 4.5 · WebGL2</span>
		</div>

		<div class="flex flex-wrap items-center gap-4 font-[var(--font-mono)] text-[11px] text-[var(--ink-muted)]">
			<a href={SITE.repoUrl} target="_blank" rel="noopener noreferrer" class="transition-colors hover:text-[var(--ink)]">
				GitHub
			</a>
			<a href={SITE.releasesUrl} target="_blank" rel="noopener noreferrer" class="transition-colors hover:text-[var(--ink)]">
				Releases
			</a>
			<a href={SITE.templatesRepoUrl} target="_blank" rel="noopener noreferrer" class="transition-colors hover:text-[var(--ink)]">
				Templates
			</a>
			<a href={SITE.issuesUrl} target="_blank" rel="noopener noreferrer" class="transition-colors hover:text-[var(--ink)]">
				Issues
			</a>
			<button
				type="button"
				onclick={() => theme.toggleShader()}
				class="cursor-pointer transition-colors hover:text-[var(--ink)]"
			>
				Shader: {theme.shaderEnabled ? 'On' : 'Off'}
			</button>
		</div>
	</div>
</footer>
