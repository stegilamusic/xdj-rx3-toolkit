<script setup lang="ts">
import TheConfirmModal from "@/components/globals/TheConfirmModal.vue";
import AddToPlaylistMenu from "@/components/library/AddToPlaylistMenu.vue";
import LibraryPlayer from "@/components/library/LibraryPlayer.vue";
import NowPlayingPanel from "@/components/library/NowPlayingPanel.vue";
import TrackMenu from "@/components/library/TrackMenu.vue";
import ToolkitFrame from "@/components/mod/ToolkitFrame.vue";
import TheStemBar from "@/components/stems/TheStemBar.vue";
import TheContent from "@/components/TheContent.vue";
import TheSidebar from "@/components/TheSidebar.vue";
import TheTopbar from "@/components/TheTopbar.vue";
import { useAppInfoStore } from "@/stores/appInfo";
import { useRx3Toolkit } from "@/use/rx3-toolkit";
import { startLibraryBackgroundAnalysis } from "@/utils/library-background";
import { nowPanel } from "@/utils/now-panel";
import { startStemsReachability } from "@/utils/stems-reach";
import { computed, onMounted, watch } from "vue";
import { useRoute } from "vue-router";

/* A destra un solo pannello alla volta: "In riproduzione" oppure gli stems in coda */
const appInfo = useAppInfoStore();
watch(
	() => nowPanel.open,
	(open) => {
		if (open && appInfo.isStemBarOpen) appInfo.toggleStemBar();
	}
);
watch(
	() => appInfo.isStemBarOpen,
	(open) => {
		if (open) nowPanel.open = false;
	},
	{ immediate: true }
);

/* Nella pagina Mod, quando il toolkit è pronto, le sue schermate prendono il posto della pagina */
const route = useRoute();
const { isReady: isToolkitReady } = useRx3Toolkit();
const isToolkitVisible = computed(
	() => route.name === "Mod" && isToolkitReady.value
);

onMounted(() => {
	// BPM e tonalità dei brani della libreria, analizzati in background
	startLibraryBackgroundAnalysis();
	// cartelle degli stems su un disco di rete: avviso se non si raggiungono
	startStemsReachability();
});
</script>

<template>
	<div id="app">
		<div class="app-shell">
			<TheTopbar />

			<div class="app-container">
				<TheSidebar />

				<div class="content-container">
					<TheContent v-show="!isToolkitVisible" />
					<ToolkitFrame :visible="isToolkitVisible" />
				</div>

				<NowPlayingPanel />

				<div class="right-panels">
					<TheStemBar />
				</div>
			</div>
		</div>

		<LibraryPlayer />

		<TheConfirmModal />
		<AddToPlaylistMenu />
		<TrackMenu />
	</div>
</template>

<style>
/* finestra nera, barra in alto, pannelli arrotondati separati da 8px */
.app-shell {
	display: flex;
	flex-direction: column;
	height: calc(100dvh - var(--player-height, 0px));
	background: var(--app-background);
	overflow: hidden;
}

.app-container {
	flex: 1;
	min-height: 0;
	display: flex;
	gap: var(--gap-panel);
	padding: 0 var(--gap-panel) var(--gap-panel);
}

.content-container {
	flex: 1;
	min-width: 0;
	display: flex;
	flex-direction: column;
	overflow: hidden;
	border-radius: var(--radius-panel);
	background: var(--main-background);
}

.right-panels {
	display: flex;
	flex-direction: column;
	flex-shrink: 0;
	gap: var(--gap-panel);
	min-height: 0;
	contain: layout style;
}
.right-panels > section {
	border-radius: var(--radius-panel);
}

@media (max-width: 767px) {
	.app-container {
		padding: 0;
	}
	.content-container {
		border-radius: 0;
		padding-bottom: calc(80px + env(safe-area-inset-bottom, 0px));
	}
}
</style>
