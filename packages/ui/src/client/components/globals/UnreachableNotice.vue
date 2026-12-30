<script setup lang="ts">
/** Avviso per una cartella che non si raggiunge (es. disco di rete spento). */
defineProps<{ title: string; text: string }>();
</script>

<template>
	<div class="unreachable-notice" role="status">
		<i class="material-icons" aria-hidden="true">cloud_off</i>
		<div>
			<p class="unreachable-notice__title">{{ title }}</p>
			<p class="unreachable-notice__text">{{ text }}</p>
		</div>
	</div>
</template>

<style scoped>
.unreachable-notice {
	display: flex;
	align-items: flex-start;
	gap: 12px;
	max-width: 48rem;
	margin: 0 0 24px;
	padding: 12px 16px;
	border: 1px solid rgba(255, 176, 32, 0.45);
	border-radius: 8px;
	background: rgba(255, 176, 32, 0.08);
}
.unreachable-notice .material-icons {
	font-size: 20px;
	color: #ffb020;
	margin-top: 2px;
}
.unreachable-notice__title {
	font-weight: 700;
	margin-bottom: 4px;
}
.unreachable-notice__text {
	font-size: 0.875rem;
	opacity: 0.75;
	overflow-wrap: anywhere;
}
</style>
