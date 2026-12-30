<script setup lang="ts">
// Cuore (preferito) + tre puntini (menu delle azioni): sempre visibili, così si capisce cosa si può fare.
import { isFavorite, toggleFavorite } from "@/utils/library-favorites";
import type { PlayerTrack } from "@/utils/library-player";
import { openTrackMenu, trackMenu } from "@/utils/library-track-menu";
import { useI18n } from "vue-i18n";

const props = defineProps<{
	track: PlayerTrack & { favorite?: number };
	queue?: PlayerTrack[];
	small?: boolean;
}>();
const { t } = useI18n();

function onMenu(e: MouseEvent) {
	if (trackMenu.open && trackMenu.track?.path === props.track.path)
		trackMenu.open = false;
	else openTrackMenu(e, props.track, props.queue || []);
}
</script>

<template>
	<span
		class="tactions"
		:class="{ 'tactions--small': small }"
		@click.stop
		@dblclick.stop
	>
		<button
			class="tactions__btn"
			:class="{ 'tactions__btn--fav': isFavorite(track) }"
			:title="
				isFavorite(track)
					? t('library.menu.unfavorite')
					: t('library.menu.favorite')
			"
			:aria-pressed="isFavorite(track)"
			@click="toggleFavorite(track)"
		>
			<i class="material-icons">{{
				isFavorite(track) ? "favorite" : "favorite_border"
			}}</i>
		</button>
		<button
			class="tactions__btn"
			:title="t('library.menu.more')"
			aria-haspopup="menu"
			@click="onMenu"
		>
			<i class="material-icons">more_vert</i>
		</button>
	</span>
</template>

<style scoped>
.tactions {
	display: inline-flex;
	flex-shrink: 0;
	align-items: center;
}
.tactions__btn {
	display: grid;
	place-items: center;
	width: 28px;
	height: 28px;
	padding: 0;
	border: 0;
	border-radius: 9999px;
	background: none;
	color: var(--foreground);
	opacity: 0.6;
	cursor: pointer;
	transition:
		opacity 0.15s ease,
		background-color 0.15s ease,
		transform 0.1s ease;
}
.tactions__btn:hover {
	opacity: 1;
	background: var(--table-highlight);
}
.tactions__btn:active {
	transform: scale(0.9);
}
.tactions__btn .material-icons {
	font-size: 20px;
}
.tactions__btn--fav {
	color: #ef4444;
	opacity: 1;
}
.tactions--small .tactions__btn {
	width: 24px;
	height: 24px;
}
.tactions--small .tactions__btn .material-icons {
	font-size: 18px;
}
</style>
