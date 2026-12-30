<script setup lang="ts">
import product from "../../../../../product.json";
import { onMounted, ref } from "vue";
import { useI18n } from "vue-i18n";

const { t } = useI18n();

const version = ref("");
onMounted(async () => {
	version.value = (await window.api?.invoke("app:getVersion")) || "";
});

const LINKS = [
	{ key: "source", icon: "code", url: product.repository },
	{ key: "issues", icon: "bug_report", url: `${product.repository}/issues` },
	{ key: "releases", icon: "get_app", url: `${product.repository}/releases` },
];

/** progetti su cui si basa l'app; gli altri componenti sono in THIRD_PARTY_NOTICES */
const CREDITS = [
	{
		name: "rx3-toolkit",
		by: "Tratosca",
		licence: "MPL-2.0",
		role: "mod",
		url: "https://github.com/Tratosca/rx3-toolkit",
	},
	{
		name: "deemix",
		by: "bambanah",
		licence: "GPL-3.0",
		role: "interface",
		url: "https://github.com/bambanah/deemix",
	},
	{
		name: "Essentia.js",
		by: "MTG, UPF",
		licence: "AGPL-3.0",
		role: "analysis",
		url: "https://github.com/MTG/essentia.js",
	},
	{
		name: "Can I Mix It?",
		by: "Tratosca",
		licence: "MIT",
		role: "quality",
		url: "https://github.com/Tratosca/can-i-mix-it",
	},
	{
		name: "FFmpeg",
		by: "FFmpeg",
		licence: "GPL-3.0",
		role: "audio",
		url: "https://ffmpeg.org/",
	},
];
</script>

<template>
	<div class="about">
		<header class="about__head">
			<div>
				<h1 class="page-title page-title--tight">{{ product.name }}</h1>
				<p class="secondary-text">
					<template v-if="version">{{ version }} · </template>GPL-3.0
				</p>
			</div>
		</header>

		<p class="about__intro">{{ t("about.intro") }}</p>

		<nav class="about__links">
			<a v-for="link in LINKS" :key="link.key" :href="link.url" target="_blank">
				<i class="material-icons" aria-hidden="true">{{ link.icon }}</i>
				{{ t(`about.links.${link.key}`) }}
			</a>
		</nav>

		<h2>{{ t("about.credits.title") }}</h2>
		<ul class="about__credits">
			<li v-for="credit in CREDITS" :key="credit.name">
				<a :href="credit.url" target="_blank">{{ credit.name }}</a>
				<span>{{ t(`about.credits.${credit.role}`) }}</span>
				<span class="secondary-text"
					>{{ credit.by }} · {{ credit.licence }}</span
				>
			</li>
		</ul>

		<p class="secondary-text about__notice">{{ t("about.notice") }}</p>
	</div>
</template>

<style scoped>
.about {
	max-width: 860px;
	margin: 0 auto;
	padding-top: 1rem;
}
.about__head {
	display: flex;
	align-items: center;
	gap: 1.25rem;
	margin-bottom: 1.5rem;
}
.about__head h1 {
	margin: 0;
}
.about__links {
	display: flex;
	flex-wrap: wrap;
	gap: 0.5rem;
	margin: 1.5rem 0 2.5rem;
}
.about__links a {
	display: inline-flex;
	align-items: center;
	gap: 0.5rem;
	height: 36px;
	padding: 0 1rem;
	border-radius: 9999px;
	background: var(--chip-bg);
	color: var(--foreground);
	font-size: 0.875rem;
	text-decoration: none;
}
.about__links a:hover {
	background: var(--chip-bg-hover);
}
.about__links .material-icons {
	font-size: 18px;
}
.about h2 {
	margin: 0 0 0.5rem;
	font-size: 1.25rem;
	font-weight: 700;
}
.about__credits li {
	display: grid;
	grid-template-columns: 10rem 1fr auto;
	gap: 1rem;
	padding: 0.75rem 0;
	border-top: 1px solid var(--border-subtle, rgba(255, 255, 255, 0.08));
	font-size: 0.875rem;
}
.about__credits a {
	color: var(--foreground);
	font-weight: 700;
}
.about__notice {
	margin-top: 1.5rem;
}
</style>
