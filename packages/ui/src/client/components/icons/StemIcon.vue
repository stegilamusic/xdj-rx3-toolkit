<script setup lang="ts">
import { computed } from "vue";
import mic from "@/assets/stems/vocals.svg?url";
import piano from "@/assets/stems/instrumental.svg?url";
import drums from "@/assets/stems/drums.svg?url";

interface Props {
	role: string;
}

const { role } = defineProps<Props>();

const maskImage = computed(() => {
	switch (role) {
		case "vocals":
			return mic;
		case "drums":
			return drums;
		case "instrumental":
			return piano;
		default:
			return mic;
	}
});
</script>

<template>
	<span
		class="stem-icon"
		:style="{
			'-webkit-mask-image': `url(${maskImage})`,
			'mask-image': `url(${maskImage})`,
		}"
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
