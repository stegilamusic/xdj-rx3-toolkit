<script setup lang="ts">
import {
	next,
	player,
	prev,
	seek,
	setVolume,
	stop,
	toggle,
	toggleMute,
	toggleShuffle,
} from "@/utils/library-player";
import { MUSICAL_NAME, splitArtists } from "@/utils/library-common";
import { goToAlbum, goToArtist } from "@/utils/library-nav";
import { openPlaylistMenu } from "@/utils/library-playlists";
import { isFavorite, toggleFavorite } from "@/utils/library-favorites";
import { nowPanel, toggleNowPanel } from "@/utils/now-panel";
import LibraryPlayerFull from "./LibraryPlayerFull.vue";
import { computed, ref, watch } from "vue";
import { useI18n } from "vue-i18n";

const { t } = useI18n();

const coverFailed = ref(false);
watch(
	() => player.current?.cover_id,
	() => (coverFailed.value = false)
);

const cover = computed(() =>
	player.current?.cover_id && !coverFailed.value
		? `rx3-cover://covers/${player.current.cover_id}`
		: null
);

// altezza della barra: TheContent riduce l'area scorrevole di questa quantità
const PLAYER_HEIGHT = "72px";
watch(
	() => !!player.current,
	(visible) =>
		document.documentElement.style.setProperty(
			"--player-height",
			visible ? PLAYER_HEIGHT : "0px"
		),
	{ immediate: true }
);

function fmt(sec: number): string {
	if (!sec || !Number.isFinite(sec)) return "0:00";
	const s = Math.floor(sec);
	return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
}

const artists = computed(() => splitArtists(player.current?.artist));

function toAlbum() {
	if (player.current?.album) goToAlbum(player.current);
}

const progress = computed(() =>
	player.duration ? (player.time / player.duration) * 100 : 0
);

function onSeek(e: Event) {
	seek(Number((e.target as HTMLInputElement).value));
}
function onVolume(e: Event) {
	setVolume(Number((e.target as HTMLInputElement).value) / 100);
}

const volumeIcon = computed(() =>
	player.muted || player.volume === 0
		? "volume_off"
		: player.volume < 0.5
			? "volume_down"
			: "volume_up"
);
</script>

<template>
	<div
		v-if="player.current"
		class="lplayer"
		role="region"
		:aria-label="t('library.player.label')"
	>
		<!-- brano -->
		<div class="lplayer__track">
			<div
				class="lplayer__cover"
				:title="t('library.player.fullscreen')"
				@click="player.full = true"
			>
				<img v-if="cover" :src="cover" alt="" @error="coverFailed = true" />
				<i v-else class="material-icons">music_note</i>
			</div>
			<div class="min-w-0">
				<p
					class="lplayer__title"
					:class="{ lplayer__link: player.current.album }"
					:title="player.current.title || player.current.filename"
					@click="toAlbum"
				>
					{{ player.current.title || player.current.filename }}
				</p>
				<p class="lplayer__artist">
					<template v-for="(a, i) in artists" :key="a">
						<span class="lplayer__link" @click="goToArtist(a)">{{ a }}</span
						><template v-if="i < artists.length - 1">, </template>
					</template>
					<template v-if="!artists.length">{{
						t("library.unknownArtist")
					}}</template>
					<template v-if="player.current.bpm">
						· {{ player.current.bpm }} BPM</template
					>
					<template v-if="player.current._camelot">
						·
						{{
							MUSICAL_NAME[player.current._camelot] || player.current._camelot
						}}</template
					>
				</p>
			</div>
		</div>

		<!-- comandi -->
		<div class="lplayer__center">
			<div class="lplayer__buttons">
				<button
					class="lplayer__btn"
					:class="{ 'lplayer__btn--active': player.shuffle }"
					:title="t('library.player.shuffle')"
					:aria-pressed="player.shuffle"
					@click="toggleShuffle"
				>
					<i class="material-icons">shuffle</i>
				</button>
				<button
					class="lplayer__btn"
					:title="t('library.player.prev')"
					@click="prev"
				>
					<i class="material-icons">skip_previous</i>
				</button>
				<button
					class="lplayer__btn lplayer__btn--main"
					:title="
						player.playing
							? t('library.player.pause')
							: t('library.player.play')
					"
					@click="toggle"
				>
					<i class="material-icons">{{
						player.playing ? "pause" : "play_arrow"
					}}</i>
				</button>
				<button
					class="lplayer__btn"
					:disabled="player.index + 1 >= player.queue.length"
					:title="t('library.player.next')"
					@click="next()"
				>
					<i class="material-icons">skip_next</i>
				</button>
			</div>
			<div class="lplayer__seek">
				<span>{{ fmt(player.time) }}</span>
				<input
					type="range"
					min="0"
					:max="player.duration || 0"
					step="0.1"
					:value="player.time"
					:style="{ '--p': progress + '%' }"
					:aria-label="t('library.player.seek')"
					@input="onSeek"
				/>
				<span>{{ fmt(player.duration) }}</span>
			</div>
			<p v-if="player.error" class="lplayer__error">
				{{ t("library.player.error") }}
			</p>
		</div>

		<!-- volume e chiusura -->
		<div class="lplayer__right">
			<button
				class="lplayer__btn"
				:class="{ 'lplayer__btn--fav': isFavorite(player.current) }"
				:title="
					isFavorite(player.current)
						? t('library.menu.unfavorite')
						: t('library.menu.favorite')
				"
				@click="toggleFavorite(player.current)"
			>
				<i class="material-icons">{{
					isFavorite(player.current) ? "favorite" : "favorite_border"
				}}</i>
			</button>
			<button
				class="lplayer__btn"
				:title="t('library.playlists.add')"
				@click="openPlaylistMenu($event, [player.current.path])"
			>
				<i class="material-icons">playlist_add</i>
			</button>
			<button
				class="lplayer__btn"
				:class="{ 'lplayer__btn--active': nowPanel.open }"
				:title="
					nowPanel.open
						? t('library.player.hidePanel')
						: t('library.player.showPanel')
				"
				:aria-pressed="nowPanel.open"
				@click="toggleNowPanel"
			>
				<i class="material-icons">art_track</i>
			</button>
			<button
				class="lplayer__btn"
				:title="t('library.player.fullscreen')"
				@click="player.full = true"
			>
				<i class="material-icons">open_in_full</i>
			</button>
			<button
				class="lplayer__btn"
				:title="t('library.player.mute')"
				@click="toggleMute"
			>
				<i class="material-icons">{{ volumeIcon }}</i>
			</button>
			<input
				class="lplayer__volume"
				type="range"
				min="0"
				max="100"
				:value="player.muted ? 0 : Math.round(player.volume * 100)"
				:style="{ '--p': (player.muted ? 0 : player.volume * 100) + '%' }"
				:aria-label="t('library.player.volume')"
				@input="onVolume"
			/>
			<button
				class="lplayer__btn"
				:title="t('library.player.close')"
				@click="stop"
			>
				<i class="material-icons">close</i>
			</button>
		</div>
	</div>
	<LibraryPlayerFull />
</template>

<style scoped>
.lplayer {
	position: fixed;
	left: 0;
	right: 0;
	bottom: 0;
	z-index: 30;
	box-sizing: border-box;
	display: grid;
	grid-template-columns: minmax(0, 1fr) minmax(0, 1.4fr) minmax(0, 1fr);
	align-items: center;
	gap: 1rem;
	height: 72px;
	padding: 0 1rem 0.25rem;
	background: var(--app-background);
	color: var(--foreground);
}
.lplayer__track {
	display: flex;
	align-items: center;
	gap: 0.75rem;
	min-width: 0;
}
.lplayer__cover {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 56px;
	height: 56px;
	flex-shrink: 0;
	border-radius: 4px;
	overflow: hidden;
	background: var(--secondary-background);
}
.lplayer__cover {
	cursor: pointer;
	transition: transform 0.15s ease;
}
.lplayer__cover:hover {
	transform: scale(1.05);
}
.lplayer__link {
	cursor: pointer;
}
.lplayer__link:hover {
	text-decoration: underline;
}
.lplayer__cover img {
	width: 100%;
	height: 100%;
	object-fit: cover;
}
.lplayer__cover .material-icons {
	opacity: 0.4;
}
.lplayer__title {
	margin: 0;
	overflow: hidden;
	font-size: 0.875rem;
	font-weight: 500;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.lplayer__artist {
	margin: 0;
	overflow: hidden;
	font-size: 0.75rem;
	color: var(--muted-foreground);
	text-overflow: ellipsis;
	white-space: nowrap;
}
.lplayer__center {
	display: flex;
	flex-direction: column;
	align-items: center;
	gap: 0.15rem;
	min-width: 0;
}
.lplayer__buttons {
	display: flex;
	align-items: center;
	gap: 0.5rem;
}
.lplayer__btn {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 2rem;
	height: 2rem;
	padding: 0;
	border: 0;
	border-radius: 9999px;
	background: none;
	color: var(--muted-foreground);
	cursor: pointer;
	transition:
		color 100ms ease,
		transform 100ms ease;
}
.lplayer__btn:hover:not([disabled]) {
	color: var(--foreground);
	transform: scale(1.06);
}
.lplayer__btn[disabled] {
	opacity: 0.3;
	cursor: default;
}
.lplayer__btn--active {
	position: relative;
	color: var(--primary-ink);
	opacity: 1;
}
.lplayer__btn--active::after {
	content: "";
	position: absolute;
	bottom: 0;
	left: 50%;
	width: 4px;
	height: 4px;
	margin-left: -2px;
	border-radius: 50%;
	background: var(--primary-color);
}
.lplayer__btn--fav {
	color: var(--primary-ink);
}
.lplayer__btn--main {
	width: 2rem;
	height: 2rem;
	margin: 0 0.5rem;
	background: var(--foreground);
	color: var(--main-background);
}
.lplayer__btn--main:hover:not([disabled]) {
	color: var(--main-background);
	transform: scale(1.06);
}
.lplayer__seek {
	display: flex;
	align-items: center;
	gap: 0.5rem;
	width: 100%;
	max-width: 45rem;
	font-size: 0.75rem;
	font-variant-numeric: tabular-nums;
	color: var(--muted-foreground);
}
.lplayer__seek input {
	flex: 1;
}
.lplayer__right {
	display: flex;
	align-items: center;
	justify-content: flex-end;
	gap: 0.25rem;
}
.lplayer__volume {
	width: 6rem;
}
.lplayer__error {
	margin: 0;
	font-size: 0.7rem;
	color: #ef4444;
}

/* cursori nello stile dell'app: traccia sottile, parte riprodotta nel colore primario */
/* barre: grigia, riempimento bianco che diventa verde al passaggio */
.lplayer input[type="range"] {
	--fill: var(--foreground);
	height: 4px;
	min-height: 0;
	padding: 0;
	border: 0;
	border-radius: 2px;
	background: linear-gradient(
		to right,
		var(--fill) 0,
		var(--fill) var(--p, 0%),
		color-mix(in srgb, var(--foreground) 30%, transparent) var(--p, 0%)
	);
	cursor: pointer;
	-webkit-appearance: none;
	appearance: none;
}
.lplayer input[type="range"]:hover {
	--fill: var(--primary-color);
}
.lplayer input[type="range"]::-webkit-slider-thumb {
	width: 12px;
	height: 12px;
	border-radius: 50%;
	background: var(--foreground);
	opacity: 0;
	-webkit-appearance: none;
}
.lplayer input[type="range"]:hover::-webkit-slider-thumb {
	opacity: 1;
}
</style>
