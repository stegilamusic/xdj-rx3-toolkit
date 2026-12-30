<script setup lang="ts">
import BaseAccordion from "@/components/globals/BaseAccordion.vue";
import FolderField from "@/components/settings/FolderField.vue";
import LalalAccount from "@/components/settings/LalalAccount.vue";
import { useAppInfoStore, type TagSetting } from "@/stores/appInfo";
import { flags } from "@/utils/flags";
import { importFromLalal, lalalImport } from "@/utils/lalal-import";
import {
	chooseLibraryFolder,
	libraryFolder,
	libraryScan,
	loadLibraryFolder,
} from "@/utils/library-background";
import { computed, onMounted, reactive } from "vue";
import { useI18n } from "vue-i18n";

const { t, locale } = useI18n();
const appInfo = useAppInfoStore();

const TAGS: Record<TagSetting, string> = {
	showBpmTag: "bpmTag",
	showKeyTag: "keyTag",
	showQualityTag: "qualityTag",
	showFormatTag: "formatTag",
};

const stems = reactive({
	stemsFolder: "",
	rx3StemsFolder: "",
	lalalImportFolder: "",
});

async function chooseStems(channel: string, setting: keyof typeof stems) {
	const folder = await window.api.invoke(channel);
	if (folder) stems[setting] = folder;
}

/** una riga sola sotto il pulsante: avanzamento, poi com'è andata */
const lalalImportStatus = computed(() => {
	const { progress, result, slow } = lalalImport;
	if (slow && progress)
		return t(
			progress.phase === "copy"
				? "settings.stems.lalalImportCopying"
				: "settings.stems.lalalImportPreparing",
			{ done: progress.done, total: progress.total }
		);
	if (!result) return "";
	if (result.problem === "importFolder")
		return t("settings.stems.lalalImportNoFolder");
	if (result.problem === "stemsFolder") return t("stemsPage.unreachable.toast");
	const { imported, already, unknown, errors } = result;
	if (!imported && !already && !unknown && !errors.length)
		return t("settings.stems.lalalImportNothing");
	return [
		t("settings.stems.lalalImportDone", imported),
		already && t("settings.stems.lalalImportAlready", already),
		unknown && t("settings.stems.lalalImportUnknown", unknown),
	]
		.filter(Boolean)
		.join(" · ");
});

onMounted(async () => {
	loadLibraryFolder();
	const saved = await window.api?.invoke("stems:getSettings");
	for (const key of Object.keys(stems) as (keyof typeof stems)[])
		stems[key] = saved?.[key] || "";
});
</script>

<template>
	<div class="settings-page">
		<h1 class="settings-page__title">{{ t("settings.title") }}</h1>

		<BaseAccordion class="settings-group" open :with-arrow="false">
			<template #title>
				<h3 class="settings-group__header">
					<i class="material-icons">language</i>{{ t("settings.languages") }}
				</h3>
			</template>
			<div class="locales">
				<button
					v-for="(flag, code) in flags"
					:key="code"
					class="locale"
					:class="{ 'is-active': locale === code }"
					:aria-pressed="locale === code"
					@click="locale = code"
				>
					<img :src="flag.flag" alt="" />
					{{ flag.name }}
				</button>
			</div>
		</BaseAccordion>

		<BaseAccordion class="settings-group" open :with-arrow="false">
			<template #title>
				<h3 class="settings-group__header">
					<i class="material-icons">web</i>
					{{ t("settings.appearance.title") }}
				</h3>
			</template>
			<label class="with-checkbox">
				<input
					type="checkbox"
					:checked="appInfo.hasSlimSidebar"
					@change="appInfo.setSlimSidebar(!appInfo.hasSlimSidebar)"
				/>
				<span class="checkbox-text">{{
					t("settings.appearance.slimSidebar")
				}}</span>
			</label>
			<label v-for="(label, tag) in TAGS" :key="tag" class="with-checkbox">
				<input
					type="checkbox"
					:checked="appInfo[tag]"
					@change="appInfo.setTag(tag, !appInfo[tag])"
				/>
				<span class="checkbox-text">{{
					t(`settings.appearance.${label}`)
				}}</span>
			</label>
		</BaseAccordion>

		<BaseAccordion class="settings-group" open :with-arrow="false">
			<template #title>
				<h3 class="settings-group__header">
					<i class="material-icons">library_music</i
					>{{ t("settings.library.title") }}
				</h3>
			</template>
			<FolderField
				:label="t('settings.library.folderLabel')"
				:folder="libraryFolder"
				:disabled="libraryScan.running"
				@choose="chooseLibraryFolder"
			/>
		</BaseAccordion>

		<BaseAccordion class="settings-group" open :with-arrow="false">
			<template #title>
				<h3 class="settings-group__header">
					<i class="material-icons">graphic_eq</i
					>{{ t("settings.stems.title") }}
				</h3>
			</template>
			<FolderField
				:label="t('settings.stems.folderLabel')"
				:folder="stems.stemsFolder"
				@choose="chooseStems('stems:selectFolder', 'stemsFolder')"
			/>
			<FolderField
				:label="t('settings.stems.rx3FolderLabel')"
				:folder="stems.rx3StemsFolder"
				@choose="chooseStems('stems:selectRx3StemsFolder', 'rx3StemsFolder')"
			/>
		</BaseAccordion>

		<BaseAccordion class="settings-group" open :with-arrow="false">
			<template #title>
				<h3 class="settings-group__header">
					<i class="material-icons">cloud</i>LALAL.AI
				</h3>
			</template>
			<LalalAccount />
			<FolderField
				:label="t('settings.stems.lalalImportFolderLabel')"
				:hint="t('settings.stems.lalalImportFolderHint')"
				:folder="stems.lalalImportFolder"
				@choose="
					chooseStems('stems:selectLalalImportFolder', 'lalalImportFolder')
				"
			/>
			<button
				class="btn btn-primary"
				:disabled="
					!stems.lalalImportFolder || !stems.stemsFolder || lalalImport.running
				"
				@click="importFromLalal"
			>
				{{ t("settings.stems.lalalImport") }}
			</button>
			<p class="secondary-text lalal-import-status" role="status">
				{{ lalalImportStatus }}
				<span
					v-if="!lalalImport.running && lalalImport.result?.errors.length"
					class="text-red-500"
				>
					{{
						t(
							"settings.stems.lalalImportErrors",
							lalalImport.result.errors.length
						)
					}}
					{{ lalalImport.result.errors[0] }}
				</span>
			</p>
		</BaseAccordion>
	</div>
</template>

<style scoped>
.locales {
	display: flex;
	gap: 0.5rem;
}
.locale {
	display: flex;
	align-items: center;
	gap: 0.625rem;
	height: 36px;
	padding: 0 0.875rem;
	border: none;
	border-radius: 9999px;
	background: var(--chip-bg);
	color: var(--foreground);
	font-size: 0.875rem;
	cursor: pointer;
}
.locale:hover {
	background: var(--chip-bg-hover);
}
.locale.is-active {
	background: var(--chip-active-bg);
	color: var(--chip-active-fg);
}
.locale img {
	width: 20px;
	height: 15px;
	border-radius: 2px;
}

/* lo spazio c'è sempre: a ogni importazione la pagina non si sposta */
.lalal-import-status {
	min-height: 1.5em;
}
</style>
