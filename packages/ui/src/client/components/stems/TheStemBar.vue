<script setup lang="ts">
import StemQueueItem from "@/components/stems/StemQueueItem.vue";
import { pinia } from "@/stores";
import { useAppInfoStore } from "@/stores/appInfo";
import { computed, onMounted, onUnmounted, ref } from "vue";
import { useI18n } from "vue-i18n";

const { t } = useI18n();

const appInfoStore = useAppInfoStore(pinia);

const stemQueue = ref<string[]>([]);
const stemList = ref<Record<string, any>>({});
const isDragging = ref(false);

const isExpanded = computed(() => appInfoStore.isStemBarOpen);
const tabWidth = computed(() => appInfoStore.sideBarTabWidth);

function onRemoveStem(id: string) {
	const index = stemQueue.value.indexOf(id);
	if (index > -1) {
		stemQueue.value.splice(index, 1);
		delete stemList.value[id];
	}
}

function cleanFinishedStems() {
	stemQueue.value
		.filter((id) => (stemList.value[id]?.progress ?? 0) >= 100)
		.forEach((id) => onRemoveStem(id));
}

function clearAllStems() {
	for (const { trackId, role, engine, progress } of Object.values(
		stemList.value
	))
		if (engine === "local" && progress < 100)
			window.api.invoke("stems:localCancel", trackId, role);
	stemQueue.value = [];
	stemList.value = {};
}

function addStem(item) {
	const id = `${item.trackId}:${item.role}`;
	if (stemList.value[id]) return;
	stemList.value[id] = { ...item, id, progress: 0 };
	stemQueue.value.push(id);
}

function updateStem(trackId: number, role: string, percent: number) {
	const id = `${trackId}:${role}`;
	const item = stemList.value[id];
	if (!item) return;
	stemList.value[id] = { ...item, progress: percent };
}

function handleDrag(event) {
	appInfoStore.setSideBarTabWidth(window.innerWidth - event.pageX + 2);
}

function startDrag() {
	isDragging.value = true;
	document.addEventListener("mousemove", handleDrag);
}

function stopDrag() {
	isDragging.value = false;
	document.removeEventListener("mousemove", handleDrag);
}

function toggleStemTab() {
	appInfoStore.toggleStemBar();
}

function openStemsFolder() {
	window.api.send("openStemsFolder");
}

onMounted(() => {
	window.api?.receive("stems:createStart", addStem);
	window.api?.receive("stems:createEnd", (p) =>
		onRemoveStem(`${p.trackId}:${p.role}`)
	);
	window.api?.receive("stems:createProgress", (p) =>
		updateStem(p.trackId, p.role, p.percent)
	);

	document.addEventListener("mouseup", stopDrag);
});

onUnmounted(() => {
	document.removeEventListener("mouseup", stopDrag);
});
</script>

<template>
	<!-- Stems sidebar -->
	<section
		id="stem_tab_container"
		class="bg-panels-bg text-foreground relative hidden overflow-hidden md:block"
		:class="{
			'tab-hidden': !isExpanded,
			'min-h-0 flex-1': isExpanded,
			'w-8 flex-none': !isExpanded,
		}"
		:style="{
			width: isExpanded ? tabWidth + 'px' : undefined,
			transition: isDragging ? 'none' : undefined,
		}"
		:data-label="t('stemsPage.title')"
		aria-label="stems"
		@click="!isExpanded && toggleStemTab()"
	>
		<!-- Drag handler -->
		<div
			v-show="isExpanded"
			class="absolute left-0 top-0 h-full w-4"
			style="cursor: ew-resize"
			@mousedown.prevent="startDrag"
		></div>

		<!-- Bar toggler -->
		<i
			id="toggle_stem_tab"
			class="material-icons m-1 shrink-0 cursor-pointer text-2xl"
			:class="{
				'ml-1': !isExpanded,
				'ml-5': isExpanded,
			}"
			:title="t('globals.toggle_stem_tab_hint')"
			@click.prevent.stop="toggleStemTab"
		></i>
		<span v-show="isExpanded" class="side-panel__title">{{
			t("stemsPage.title")
		}}</span>

		<!-- Bar buttons -->
		<div
			class="absolute right-0 top-0"
			style="transition: opacity 120ms ease"
			:class="{
				'invisible opacity-0': !isExpanded,
				'visible opacity-100': isExpanded,
			}"
		>
			<i
				class="material-icons m-1 cursor-pointer text-2xl"
				:title="t('globals.open_stems_folder')"
				@click="openStemsFolder"
			>
				folder_open
			</i>
			<i
				class="material-icons m-1 cursor-pointer text-2xl"
				:title="t('globals.clean_stem_queue_hint')"
				@click="cleanFinishedStems"
			>
				clear_all
			</i>
			<i
				class="material-icons m-1 cursor-pointer text-2xl"
				:title="t('globals.cancel_queue_hint')"
				@click="clearAllStems"
			>
				delete_sweep
			</i>
		</div>

		<div v-show="isExpanded" id="stem_list" class="w-full pr-2">
			<StemQueueItem
				v-for="id in stemQueue"
				:key="id"
				:stem-item="stemList[id]"
				@remove-stem="onRemoveStem"
			/>
			<div v-if="!stemQueue.length" class="side-panel__empty">
				<i class="material-icons">graphic_eq</i>
				<p class="side-panel__empty-title">{{ t("globals.stemsEmpty") }}</p>
				<p>{{ t("globals.stemsEmptyHint") }}</p>
			</div>
		</div>
	</section>
</template>

<style scoped>
#stem_tab_container {
	contain: layout style;
}

#toggle_stem_tab {
	width: 25px;
	height: 25px;
}
#toggle_stem_tab::before {
	font-family: "Material Icons";
	font-style: normal;
	font-weight: 400;
	content: "chevron_right";
}

#stem_tab_container.tab-hidden {
	cursor: pointer;
}
#stem_tab_container.tab-hidden:hover {
	background: var(--secondary-background, #1f1f1f);
}
#stem_tab_container.tab-hidden #toggle_stem_tab::before {
	content: "chevron_left";
}
#stem_tab_container.tab-hidden::after {
	content: attr(data-label);
	display: flex;
	align-items: center;
	writing-mode: vertical-rl;
	line-height: 2rem;
	/* spazio sotto la scritta: senza, l'ultima lettera tocca il bordo arrotondato */
	padding-bottom: 0.75rem;
}

#stem_list {
	height: calc(100% - 32px);
	padding-left: 28px;
	overflow-y: scroll;
}
#stem_list::-webkit-scrollbar {
	width: 10px;
}
#stem_list::-webkit-scrollbar-track {
	background: var(--panels-background);
}
#stem_list::-webkit-scrollbar-thumb {
	background: var(--panels-scroll);
	border-radius: 4px;
	width: 6px;
	padding: 0px 2px;
}
</style>
