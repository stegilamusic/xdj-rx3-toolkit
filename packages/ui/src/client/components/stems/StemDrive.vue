<script setup lang="ts">
import { onBeforeUnmount, onMounted, watch } from "vue";
import { useI18n } from "vue-i18n";
import { formatSize } from "@/utils/library-common";
import { errorText } from "@/utils/error-text";
import {
	cancelStemDriveCopy,
	chooseStemDrive,
	copyToStemDrive,
	loadStemDrive,
	stemDrive,
} from "@/utils/stem-drive";
import { stemRefreshTick } from "@/utils/stem-refresh";
import { toast } from "@/utils/toasts";

const { t } = useI18n();

async function copy() {
	try {
		const count = await copyToStemDrive();
		if (count) toast(t("stemsPage.drive.copied", { count }), "usb");
	} catch (e) {
		toast(errorText(e, t("stemsPage.drive.failed")), "error");
	}
}

onMounted(() => {
	void loadStemDrive();
	// la chiavetta può essere stata inserita o riempita nel frattempo
	window.addEventListener("focus", loadStemDrive);
});
onBeforeUnmount(() => window.removeEventListener("focus", loadStemDrive));
watch(stemRefreshTick, loadStemDrive);
</script>

<template>
	<p
		v-if="stemDrive.loaded"
		class="secondary-text stem-drive"
		aria-live="polite"
	>
		<span>{{ t("stemsPage.drive.label") }}</span>
		<button
			class="stem-drive__item"
			:title="t('stemsPage.drive.choose')"
			:disabled="!!stemDrive.copying"
			@click="chooseStemDrive"
		>
			<i class="material-icons" aria-hidden="true">usb</i>
			{{ stemDrive.drive ? stemDrive.drive.name : t("stemsPage.drive.choose") }}
		</button>
		<template v-if="stemDrive.copying">
			<span>{{ t("stemsPage.drive.copying", stemDrive.copying) }}</span>
			<button class="stem-drive__item" @click="cancelStemDriveCopy">
				{{ t("globals.cancel") }}
			</button>
		</template>
		<template v-else-if="stemDrive.drive">
			<span v-if="!stemDrive.drive.connected">{{
				t("stemsPage.drive.away")
			}}</span>
			<span v-else-if="!stemDrive.drive.tracks">{{
				t("stemsPage.drive.empty")
			}}</span>
			<template v-else>
				<span>{{
					t("stemsPage.drive.status", {
						done: stemDrive.drive.done,
						tracks: stemDrive.drive.tracks,
					})
				}}</span>
				<button
					v-if="stemDrive.drive.ready"
					class="stem-drive__item stem-drive__item--copy"
					:title="t('stemsPage.drive.hint')"
					@click="copy"
				>
					{{
						t("stemsPage.drive.copy", {
							count: stemDrive.drive.ready,
							size: formatSize(stemDrive.drive.bytes ?? 0),
						})
					}}
				</button>
			</template>
		</template>
	</p>
</template>

<style scoped>
.stem-drive {
	display: flex;
	flex-wrap: wrap;
	align-items: center;
	gap: 0.375rem;
	min-height: 32px;
	margin: -0.5rem 0 1rem;
}
.stem-drive__item {
	display: inline-flex;
	align-items: center;
	gap: 0.25rem;
	min-height: 0;
	margin: 0;
	padding: 0.25rem 0.75rem;
	border: 0;
	border-radius: 999px;
	background: var(--secondary-background);
	color: var(--foreground);
	font: inherit;
	font-weight: 700;
}
.stem-drive__item:hover:enabled {
	background: var(--surface-hover);
}
.stem-drive__item:disabled {
	opacity: 0.5;
}
.stem-drive__item .material-icons {
	margin-left: -0.25rem;
	font-size: 16px;
	opacity: 0.6;
}
.stem-drive__item--copy {
	background: var(--primary-color);
	color: var(--primary-text);
}
.stem-drive__item--copy:hover:enabled {
	background: var(--primary-color);
	filter: brightness(1.08);
}
</style>
