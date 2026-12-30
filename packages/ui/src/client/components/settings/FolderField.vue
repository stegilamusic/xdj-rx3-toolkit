<script setup lang="ts">
import { useI18n } from "vue-i18n";

defineProps<{
	label: string;
	folder: string;
	hint?: string;
	disabled?: boolean;
}>();
defineEmits<{ choose: [] }>();

const { t } = useI18n();
</script>

<template>
	<div class="folder-field">
		<p>{{ label }}</p>
		<p v-if="hint" class="secondary-text">{{ hint }}</p>
		<div class="flex items-center">
			<input
				:value="folder"
				readonly
				type="text"
				:placeholder="t('settings.folder.none')"
				:aria-label="label"
			/>
			<button
				class="btn btn-primary btn-only-icon ml-2"
				:title="t('settings.folder.choose')"
				:aria-label="`${t('settings.folder.choose')}: ${label}`"
				:disabled="disabled"
				@click="$emit('choose')"
			>
				<i class="material-icons">folder</i>
			</button>
		</div>
	</div>
</template>

<style scoped>
.folder-field > * + * {
	margin-top: 0.5rem;
}
</style>
