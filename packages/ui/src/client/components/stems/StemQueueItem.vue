<script setup lang="ts">
import { computed } from "vue";
import { useI18n } from "vue-i18n";

interface Props {
	stemItem: {
		id: string;
		trackId: number;
		role: string;
		title: string;
		artist: string;
		cover: string;
		progress: number;
		stemsFolder: string;
		engine?: "lalal" | "local";
	};
}
const { stemItem } = defineProps<Props>();
const emit = defineEmits(["remove-stem"]);
const { t } = useI18n();

const finished = computed(() => stemItem.progress >= 100);

// ogni stem nel suo colore, come nella pagina Stems
const barColor = computed(() =>
	["vocals", "instrumental", "drums"].includes(stemItem.role)
		? `var(--stem-${stemItem.role})`
		: "var(--primary-color)"
);

const barStyle = computed(() => ({
	width: finished.value
		? "100%"
		: `${Math.min(Math.max(stemItem.progress, 0), 100)}%`,
	backgroundColor: barColor.value,
}));

const roleLabel = computed(() => {
	switch (stemItem.role) {
		case "vocals":
			return "VOCAL";
		case "drums":
			return "DRUMS";
		case "instrumental":
			return "INST";
		default:
			return stemItem.role.toUpperCase();
	}
});

/** su questo computer un brano in coda o a metà si può annullare davvero */
const cancellable = computed(
	() => !finished.value && stemItem.engine === "local"
);

function onRemoveStem() {
	if (cancellable.value)
		window.api.invoke("stems:localCancel", stemItem.trackId, stemItem.role);
	emit("remove-stem", stemItem.id);
}
</script>

<template>
	<div class="stem-object">
		<div class="stem-info">
			<div class="coverart relative rounded">
				<img
					v-if="stemItem.cover"
					width="75px"
					:src="stemItem.cover"
					:alt="`Cover ${stemItem.title}`"
				/>
				<i v-else class="material-icons no-cover" aria-hidden="true"
					>music_note</i
				>
				<span class="tag" :style="{ backgroundColor: barColor }">{{
					roleLabel
				}}</span>
			</div>

			<div class="download-info-data">
				<span class="download-line">{{ stemItem.title }}</span>
				<span class="stem-slim-separator"> - </span>
				<span>{{ stemItem.artist }}</span>
			</div>
		</div>

		<div class="download-bar">
			<div class="progress">
				<div
					class="stem-progress"
					:class="{ determinate: finished }"
					:style="barStyle"
				/>
			</div>
			<i
				v-if="finished"
				class="material-icons queue_icon stem_icon"
				@click="onRemoveStem"
			>
				done
			</i>
			<i
				v-else
				class="material-icons queue_icon stem_icon"
				:title="cancellable ? t('stemsPage.local.cancel') : undefined"
				@click="onRemoveStem"
			>
				delete_forever
			</i>
		</div>
	</div>
</template>

<style scoped>
.stem-object {
	padding-bottom: 8px;
}
.stem-object .stem-info {
	display: flex;
	align-items: center;
}
.stem-object .coverart {
	height: 75px;
	width: 75px;
	flex: 0 0 75px;
	overflow: hidden;
}
.stem-object .no-cover {
	display: grid;
	place-items: center;
	height: 100%;
	background: var(--secondary-background);
	color: var(--muted-foreground);
}
.stem-object .coverart .tag {
	position: absolute;
	bottom: 0px;
	right: 0px;
	color: #fff;
	text-transform: uppercase;
	font-size: 0.65rem;
	font-weight: 700;
	letter-spacing: 0.05em;
	padding: 2px 6px;
	border-radius: 2px;
	opacity: 0.95;
}
.stem-object .download-line {
	display: block;
	overflow: hidden;
	white-space: nowrap;
	text-overflow: ellipsis;
}
.stem-object .download-info-data {
	flex: 1 50%;
	margin-left: 8px;
	overflow: hidden;
}
.stem-object .stem-slim-separator {
	display: none;
}
.stem-object > .download-bar {
	display: flex;
	align-items: center;
	height: 24px;
}
.stem-object > .download-bar > .queue_icon {
	margin-left: 8px;
	cursor: pointer;
}
.stem-object > .download-bar > .progress {
	margin: 0;
	flex: 1;
}
.stem-object > .download-bar > .stem_icon {
	color: var(--foreground);
	opacity: 0.8;
	font-size: 1.5rem;
}
.progress {
	position: relative;
	height: 4px;
	display: block;
	width: 100%;
	background-color: var(--secondary-background);
	border-radius: 2px;
	margin: 0.5rem 0 1rem 0;
	overflow: hidden;
}
.progress .stem-progress {
	position: absolute;
	top: 0;
	left: 0;
	bottom: 0;
	transition: width 0.3s linear;
}
</style>
