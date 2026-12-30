<script setup lang="ts">
import { useI18n } from "vue-i18n";

const { t } = useI18n();
const STEPS = ["step1", "step2", "step3", "lastStep"];
</script>

<template>
	<div class="settings-page">
		<h1 class="page-title">{{ t("settings.stems.apiKeyHelp") }}</h1>
		<p>{{ t("settings.stems.howTo.prologue.p1") }}</p>
		<p>{{ t("settings.stems.howTo.prologue.p2") }}</p>
		<ol class="steps">
			<li v-for="step in STEPS" :key="step">
				{{ t(`settings.stems.howTo.steps.${step}`) }}
			</li>
		</ol>
		<i18n-t keypath="settings.stems.howTo.officialDocs.text" tag="p">
			<template #link>
				<a href="https://www.lalal.ai/api/help/" target="_blank">{{
					t("settings.stems.howTo.officialDocs.link")
				}}</a>
			</template>
		</i18n-t>
	</div>
</template>

<style scoped>
p {
	margin-bottom: 0.75rem;
}
.steps {
	margin-bottom: 0.75rem;
	padding-left: 1.25rem;
	list-style: decimal;
}
</style>
