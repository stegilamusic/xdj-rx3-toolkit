<script setup lang="ts">
import { useRx3Toolkit } from "@/use/rx3-toolkit";
import { computed, onMounted } from "vue";
import { useI18n } from "vue-i18n";

/**
 * Pagina "Mod" finché il toolkit non è pronto: quando lo è, App.vue mostra al
 * suo posto le schermate del toolkit (components/mod/ToolkitFrame.vue).
 */
const { t } = useI18n();
const { toolkit, checkToolkit, prepareToolkit } = useRx3Toolkit();

const PYTHON_PAGE = "https://www.python.org/downloads/";
const FEATURES = {
	modules: "extension",
	samples: "apps",
	logo: "image",
	stems: "graphic_eq",
};

const isBusy = computed(
	() => toolkit.state === "checking" || toolkit.state === "preparing"
);

onMounted(checkToolkit);
</script>

<template>
	<div class="mod-page">
		<h1 class="page-title page-title--tight">{{ t("modPage.title") }}</h1>
		<p class="mod-page__intro">{{ t("modPage.intro") }}</p>

		<section class="mod-page__setup" aria-live="polite">
			<div v-if="isBusy" class="mod-page__row">
				<i class="material-icons spin" aria-hidden="true">sync</i>
				<p>
					{{
						toolkit.state === "checking"
							? t("modPage.checking")
							: t(`modPage.preparing.${toolkit.stage}`)
					}}
				</p>
			</div>

			<template v-else-if="toolkit.state === 'setup'">
				<h2>{{ t("modPage.setup.title") }}</h2>
				<p>{{ t("modPage.setup.text", { version: toolkit.python }) }}</p>
				<button class="btn btn-primary" @click="prepareToolkit">
					{{ t("modPage.setup.action") }}
				</button>
			</template>

			<template v-else-if="toolkit.state === 'python'">
				<h2>{{ t("modPage.python.title") }}</h2>
				<p>{{ t("modPage.python.text") }}</p>
				<div class="mod-page__row">
					<a class="btn btn-primary" :href="PYTHON_PAGE" target="_blank">
						{{ t("modPage.python.action") }}
					</a>
					<button class="btn btn-flat" @click="checkToolkit">
						{{ t("modPage.checkAgain") }}
					</button>
				</div>
			</template>

			<template v-else-if="toolkit.state === 'venv'">
				<h2>{{ t("modPage.venv.title") }}</h2>
				<p>{{ t("modPage.venv.text") }}</p>
				<code>sudo apt install python3-venv</code>
				<button class="btn btn-primary" @click="checkToolkit">
					{{ t("modPage.checkAgain") }}
				</button>
			</template>

			<template v-else-if="toolkit.state === 'failed'">
				<h2>{{ t("modPage.failed.title") }}</h2>
				<p>{{ t("modPage.failed.text") }}</p>
				<button class="btn btn-primary" @click="prepareToolkit">
					{{ t("modPage.failed.action") }}
				</button>
				<details>
					<summary>{{ t("modPage.failed.details") }}</summary>
					<pre>{{ toolkit.error }}</pre>
				</details>
			</template>
		</section>

		<ul class="mod-page__features">
			<li v-for="(icon, feature) in FEATURES" :key="feature">
				<i class="material-icons" aria-hidden="true">{{ icon }}</i>
				<div>
					<p class="mod-page__feature">
						{{ t(`modPage.features.${feature}.title`) }}
					</p>
					<p class="secondary-text">
						{{ t(`modPage.features.${feature}.text`) }}
					</p>
				</div>
			</li>
		</ul>
	</div>
</template>

<style scoped>
.mod-page__intro {
	max-width: 48rem;
	margin-bottom: 1.5rem;
	font-size: 0.9rem;
	opacity: 0.75;
}
.mod-page__setup {
	display: flex;
	flex-direction: column;
	align-items: flex-start;
	gap: 0.75rem;
	margin-bottom: 2rem;
	padding: 1.25rem;
	border-radius: 8px;
	background: var(--surface);
	font-size: 0.9rem;
}
.mod-page__setup h2 {
	font-size: 1.1rem;
}
.mod-page__setup > p {
	max-width: 48rem;
}
.mod-page__setup .btn {
	display: inline-flex;
	align-items: center;
}
.mod-page__row {
	display: flex;
	align-items: center;
	gap: 0.75rem;
}
.mod-page__setup code,
.mod-page__setup pre {
	max-width: 100%;
	padding: 0.5rem 0.75rem;
	border-radius: 6px;
	background: var(--app-background);
	font-size: 0.8125rem;
	white-space: pre-wrap;
	overflow-wrap: anywhere;
	user-select: text;
}
.mod-page__setup details {
	width: 100%;
	color: var(--muted-foreground);
}
.mod-page__setup summary {
	margin-bottom: 0.5rem;
	cursor: pointer;
}
.mod-page__features {
	display: grid;
	grid-template-columns: repeat(auto-fit, minmax(300px, 1fr));
	gap: 1.25rem 2rem;
	font-size: 0.875rem;
}
.mod-page__features li {
	display: flex;
	gap: 1rem;
}
.mod-page__features .material-icons {
	font-size: 22px;
	color: var(--muted-foreground);
}
.mod-page__feature {
	font-size: 0.9375rem;
	font-weight: 700;
}
</style>
