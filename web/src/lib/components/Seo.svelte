<script lang="ts">
	import { page } from '$app/state';
	import { SITE } from '$lib/data/site';

	const SITE_ORIGIN = 'https://anm-labs.github.io';
	const SITE_BASE = '/iota-studio';
	const DEFAULT_IMAGE = `${SITE_ORIGIN}${SITE_BASE}/og-default.png`;

	interface Props {
		title: string;
		description?: string;
		image?: string;
		imageAlt?: string;
	}

	let {
		title,
		description = SITE.description,
		image,
		imageAlt
	}: Props = $props();

	const canonicalUrl = $derived.by(() => {
		const path = page.url.pathname;
		if (path.startsWith(SITE_BASE)) return `${SITE_ORIGIN}${path}`;
		return `${SITE_ORIGIN}${SITE_BASE}${path.startsWith('/') ? path : `/${path}`}`;
	});

	const resolvedImage = $derived(!image ? DEFAULT_IMAGE : image);
	const resolvedAlt = $derived(imageAlt ?? title);
</script>

<svelte:head>
	<title>{title}</title>
	<meta name="description" content={description} />
	<link rel="canonical" href={canonicalUrl} />

	<meta property="og:site_name" content={SITE.name} />
	<meta property="og:type" content="website" />
	<meta property="og:url" content={canonicalUrl} />
	<meta property="og:title" content={title} />
	<meta property="og:description" content={description} />
	<meta property="og:image" content={resolvedImage} />
	<meta property="og:image:alt" content={resolvedAlt} />
	{#if !image}
		<meta property="og:image:width" content="1200" />
		<meta property="og:image:height" content="630" />
	{/if}

	<meta name="twitter:card" content="summary_large_image" />
	<meta name="twitter:title" content={title} />
	<meta name="twitter:description" content={description} />
	<meta name="twitter:image" content={resolvedImage} />
	<meta name="twitter:image:alt" content={resolvedAlt} />
</svelte:head>
