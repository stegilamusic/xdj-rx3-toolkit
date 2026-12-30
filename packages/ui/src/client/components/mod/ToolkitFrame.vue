<script setup lang="ts">
import { ref, watch } from "vue";
import { useI18n } from "vue-i18n";

/**
 * Le schermate del toolkit RX3. La cornice nasce alla prima visita e poi resta:
 * cambiando pagina non si perdono le scelte fatte né le attività in corso.
 */
const props = defineProps<{ visible: boolean }>();

const { t } = useI18n();
const opened = ref(false);
const frame = ref<HTMLIFrameElement | null>(null);

watch(
	() => props.visible,
	(visible) => {
		if (visible) opened.value = true;
		// uscendo si fermano gli ascolti, tornando si cercano le attività in corso
		frame.value?.contentWindow?.dispatchEvent(
			new Event(visible ? "toolkitshow" : "toolkithide")
		);
	},
	{ immediate: true }
);
</script>

<template>
	<iframe
		v-if="opened"
		v-show="visible"
		ref="frame"
		class="toolkit-frame"
		src="/mod/index.html"
		:title="t('modPage.title')"
	></iframe>
</template>

<style scoped>
.toolkit-frame {
	flex: 1;
	width: 100%;
	min-height: 0;
	border: none;
	background: var(--main-background);
}
</style>
