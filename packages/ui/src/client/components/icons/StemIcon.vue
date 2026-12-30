<script setup lang="ts">
import { computed } from "vue";
import vocals from "@/assets/stems/vocals.svg?url";
import instrumental from "@/assets/stems/instrumental.svg?url";
import drums from "@/assets/stems/drums.svg?url";

interface Props {
	role: string;
}

const { role } = defineProps<Props>();

const ICONS: Record<string, string> = { vocals, instrumental, drums };

// tra virgolette: un SVG incluso nella pagina contiene caratteri che url() da
// solo non accetta
const mask = computed(() => `url("${ICONS[role] ?? vocals}")`);
</script>

<template>
	<span
		class="stem-icon"
		:style="{ '-webkit-mask-image': mask, 'mask-image': mask }"
		aria-hidden="true"
	/>
</template>

<style scoped>
.stem-icon {
	display: inline-block;
	background-color: currentColor;
	-webkit-mask-size: contain;
	mask-size: contain;
	-webkit-mask-repeat: no-repeat;
	mask-repeat: no-repeat;
	-webkit-mask-position: center;
	mask-position: center;
	width: 100%;
	height: 100%;
}
</style>
