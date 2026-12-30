<script setup lang="ts">
/*
 * Pannello "In riproduzione" a destra: copertina grande, titolo e artisti,
 * preferito, artista,
 * prossimo brano in coda e i dettagli utili a un DJ (BPM, tonalità, formato).
 */
import { artistPhoto } from "@/utils/artist-photos";
import {
	formatBpm,
	splitArtists,
	toCamelot,
	keyStyle,
	MUSICAL_NAME,
} from "@/utils/library-common";
import { isFavorite, toggleFavorite } from "@/utils/library-favorites";
import { goToAlbum, goToArtist, goToPlaylist } from "@/utils/library-nav";
import { player, playIndex, showQueue } from "@/utils/library-player";
import { playlists } from "@/utils/library-playlists";
import { nowPanel, playingPlaylist } from "@/utils/now-panel";
import { computed, ref, watch } from "vue";
import { useI18n } from "vue-i18n";

const { t } = useI18n();

const track = computed(() => player.current);
const visible = computed(() => nowPanel.open && !!track.value);

const coverFailed = ref(false);
watch(
	() => track.value?.cover_id,
	() => (coverFailed.value = false)
);
const cover = computed(() =>
	track.value?.cover_id && !coverFailed.value
		? `rx3-cover://covers/${track.value.cover_id}`
		: null
);

const artists = computed(() => splitArtists(track.value?.artist));
const mainArtist = computed(() => artists.value[0] || "");

/** playlist da cui si sta ascoltando (la coda coincide con i suoi brani) */
const sourcePlaylist = computed(() =>
	playingPlaylist(player.queue, playlists.list)
);
const sourceLabel = computed(
	() =>
		sourcePlaylist.value?.name ||
		track.value?.album ||
		t("library.player.nowPlaying")
);
function openSource() {
	if (sourcePlaylist.value) goToPlaylist(sourcePlaylist.value.id);
	else if (track.value?.album) goToAlbum(track.value);
}

const upNext = computed(() => {
	const i = player.index + 1;
	return i > 0 && i < player.queue.length
		? { track: player.queue[i], index: i }
		: null;
});
function upNextCover(tr: { cover_id?: string }) {
	return tr.cover_id ? `rx3-cover://covers/${tr.cover_id}` : null;
}

/** la foto scelta per l'artista, altrimenti la copertina del brano */
const artistImage = computed(
	() => artistPhoto(mainArtist.value) || cover.value
);

const camelot = computed(() =>
	track.value ? track.value._camelot || toCamelot(track.value.musical_key) : ""
);
const formatLabel = computed(() => {
	const tr = track.value;
	if (!tr) return "";
	const parts = [tr.codec];
	if (tr.bitrate) parts.push(`${Math.round(tr.bitrate)} kbps`);
	return parts.filter(Boolean).join(" · ");
});
</script>

<template>
	<aside
		v-if="visible && track"
		class="npanel"
		:aria-label="t('library.player.nowPlaying')"
	>
		<header class="npanel__head">
			<button class="npanel__source" :title="sourceLabel" @click="openSource">
				{{ sourceLabel }}
			</button>
			<button
				class="npanel__icon"
				:title="t('library.player.hidePanel')"
				:aria-label="t('library.player.hidePanel')"
				@click="nowPanel.open = false"
			>
				<i class="material-icons">close</i>
			</button>
		</header>

		<div class="npanel__scroll">
			<div class="npanel__cover" @click="player.full = true">
				<img v-if="cover" :src="cover" alt="" @error="coverFailed = true" />
				<i v-else class="material-icons">music_note</i>
			</div>

			<div class="npanel__title-row">
				<div class="min-w-0">
					<h2 class="npanel__title" :title="track.title || track.filename">
						<span
							:class="{ npanel__link: track.album }"
							@click="track.album && goToAlbum(track)"
							>{{ track.title || track.filename }}</span
						>
					</h2>
					<p class="npanel__artists">
						<template v-for="(a, i) in artists" :key="a">
							<span class="npanel__link" @click="goToArtist(a)">{{ a }}</span
							><template v-if="i < artists.length - 1">, </template>
						</template>
					</p>
				</div>
				<button
					class="npanel__fav"
					:class="{ 'is-on': isFavorite(track) }"
					:title="
						isFavorite(track)
							? t('library.menu.unfavorite')
							: t('library.menu.favorite')
					"
					@click="toggleFavorite(track)"
				>
					<i class="material-icons">{{
						isFavorite(track) ? "check_circle" : "add_circle_outline"
					}}</i>
				</button>
			</div>

			<!-- dettagli per DJ -->
			<section class="npanel__card">
				<h3 class="npanel__card-title">{{ t("library.player.details") }}</h3>
				<dl class="npanel__facts">
					<div>
						<dt>{{ t("library.bpm") }}</dt>
						<dd>{{ formatBpm(track.bpm) }}</dd>
					</div>
					<div>
						<dt>{{ t("library.key") }}</dt>
						<dd>
							<span
								v-if="camelot"
								class="npanel__key"
								:style="keyStyle(camelot)"
								>{{ MUSICAL_NAME[camelot] || camelot }}</span
							>
							<template v-else>—</template>
						</dd>
					</div>
					<div v-if="formatLabel">
						<dt>{{ t("library.format") }}</dt>
						<dd>{{ formatLabel }}</dd>
					</div>
					<div v-if="track.year">
						<dt>{{ t("library.year") }}</dt>
						<dd>{{ track.year }}</dd>
					</div>
					<div v-if="track.album" class="npanel__fact--wide">
						<dt>{{ t("library.album") }}</dt>
						<dd>
							<span class="npanel__link" @click="goToAlbum(track)">{{
								track.album
							}}</span>
						</dd>
					</div>
				</dl>
			</section>

			<!-- artista -->
			<section v-if="mainArtist" class="npanel__card npanel__artist">
				<div
					class="npanel__artist-img"
					:style="
						artistImage
							? { backgroundImage: `url(${JSON.stringify(artistImage)})` }
							: undefined
					"
				>
					<h3 class="npanel__card-title">
						{{ t("library.player.aboutArtist") }}
					</h3>
				</div>
				<div class="npanel__artist-body">
					<p class="npanel__artist-name">{{ mainArtist }}</p>
					<button class="npanel__pill" @click="goToArtist(mainArtist)">
						{{ t("library.player.goArtist") }}
					</button>
				</div>
			</section>

			<!-- prossimo in coda -->
			<section v-if="upNext" class="npanel__card">
				<div class="npanel__card-head">
					<h3 class="npanel__card-title">{{ t("library.player.upNext") }}</h3>
					<button class="npanel__text-btn" @click="showQueue">
						{{ t("library.player.openQueue") }}
					</button>
				</div>
				<button class="npanel__next" @click="playIndex(upNext.index)">
					<span class="npanel__next-cover">
						<img
							v-if="upNextCover(upNext.track)"
							:src="upNextCover(upNext.track)!"
							alt=""
						/>
						<i v-else class="material-icons">music_note</i>
						<i class="material-icons npanel__next-play">play_arrow</i>
					</span>
					<span class="min-w-0">
						<span class="npanel__next-title">{{
							upNext.track.title || upNext.track.filename
						}}</span>
						<span class="npanel__next-artist">{{ upNext.track.artist }}</span>
					</span>
				</button>
			</section>
		</div>
	</aside>
</template>

<style scoped>
.npanel {
	display: flex;
	flex-direction: column;
	width: 340px;
	flex-shrink: 0;
	min-height: 0;
	border-radius: var(--radius-panel);
	background: var(--panels-background, #121212);
	color: var(--foreground);
	overflow: hidden;
}
@media (max-width: 1180px) {
	.npanel {
		display: none;
	}
}
.npanel__head {
	display: flex;
	align-items: center;
	justify-content: space-between;
	gap: 0.5rem;
	padding: 1rem 1rem 0.5rem;
}
.npanel__source {
	min-width: 0;
	overflow: hidden;
	padding: 0;
	border: none;
	background: none;
	color: var(--foreground);
	font-size: 1rem;
	font-weight: 700;
	text-align: left;
	text-overflow: ellipsis;
	white-space: nowrap;
	cursor: pointer;
}
.npanel__source:hover {
	text-decoration: underline;
}
.npanel__icon {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 32px;
	height: 32px;
	flex-shrink: 0;
	border: none;
	border-radius: 9999px;
	background: transparent;
	color: var(--muted-foreground);
	cursor: pointer;
	transition:
		background 100ms ease,
		color 100ms ease;
}
.npanel__icon:hover {
	background: var(--secondary-background);
	color: var(--foreground);
}
.npanel__icon .material-icons {
	font-size: 20px;
}

.npanel__scroll {
	flex: 1;
	min-height: 0;
	overflow-y: auto;
	padding: 0.5rem 1rem 1rem;
}
.npanel__scroll::-webkit-scrollbar-thumb {
	background: transparent;
}
.npanel__scroll:hover::-webkit-scrollbar-thumb {
	background: var(--scroll-thumb-hover);
}

.npanel__cover {
	display: flex;
	align-items: center;
	justify-content: center;
	aspect-ratio: 1;
	width: 100%;
	overflow: hidden;
	border-radius: 8px;
	background: var(--cover-placeholder);
	box-shadow: var(--cover-shadow);
	cursor: pointer;
}
.npanel__cover img {
	width: 100%;
	height: 100%;
	object-fit: cover;
}
.npanel__cover > .material-icons {
	font-size: 96px;
	color: var(--muted-foreground);
	opacity: 0.4;
}

.npanel__title-row {
	display: flex;
	align-items: center;
	gap: 0.75rem;
	margin: 1rem 0 1.25rem;
}
.npanel__title-row > .min-w-0 {
	flex: 1;
}
.npanel__title {
	margin: 0;
	overflow: hidden;
	font-size: 1.5rem;
	font-weight: 700;
	letter-spacing: -0.02em;
	line-height: 1.2;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.npanel__artists {
	margin: 0.25rem 0 0;
	overflow: hidden;
	font-size: 1rem;
	color: var(--muted-foreground);
	text-overflow: ellipsis;
	white-space: nowrap;
}
.npanel__link {
	cursor: pointer;
}
.npanel__link:hover {
	color: var(--foreground);
	text-decoration: underline;
}
.npanel__fav {
	display: flex;
	flex-shrink: 0;
	padding: 0;
	border: none;
	background: none;
	color: var(--muted-foreground);
	cursor: pointer;
	transition:
		color 100ms ease,
		transform 100ms ease;
}
.npanel__fav:hover {
	color: var(--foreground);
	transform: scale(1.06);
}
.npanel__fav.is-on {
	color: var(--primary-ink);
}
.npanel__fav .material-icons {
	font-size: 26px;
}

.npanel__card {
	margin-bottom: 1rem;
	padding: 1rem;
	border-radius: 8px;
	background: var(--surface-hover);
}
.npanel__card-head {
	display: flex;
	align-items: center;
	justify-content: space-between;
	margin-bottom: 0.75rem;
}
.npanel__card-title {
	margin: 0;
	font-size: 1rem;
	font-weight: 700;
}
.npanel__card > .npanel__card-title {
	margin-bottom: 0.75rem;
}
.npanel__text-btn {
	padding: 0;
	border: none;
	background: none;
	color: var(--muted-foreground);
	font-size: 0.875rem;
	font-weight: 700;
	cursor: pointer;
}
.npanel__text-btn:hover {
	color: var(--foreground);
	text-decoration: underline;
}
.npanel__muted {
	margin: 0.25rem 0 0;
	font-size: 0.875rem;
	color: var(--muted-foreground);
}

.npanel__facts {
	display: grid;
	grid-template-columns: 1fr 1fr;
	gap: 0.75rem 1rem;
	margin: 0;
}
.npanel__facts dt {
	font-size: 0.75rem;
	color: var(--muted-foreground);
}
.npanel__facts dd {
	margin: 0.125rem 0 0;
	overflow: hidden;
	font-size: 0.9375rem;
	font-weight: 700;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.npanel__fact--wide {
	grid-column: 1 / -1;
}
.npanel__key {
	display: inline-block;
	padding: 0 0.4rem;
	border-radius: 4px;
	font-size: 0.8125rem;
}

.npanel__artist {
	padding: 0;
	overflow: hidden;
}
.npanel__artist-img {
	display: flex;
	align-items: flex-start;
	min-height: 200px;
	padding: 1rem;
	background:
		linear-gradient(to bottom, rgba(0, 0, 0, 0.55), transparent 45%),
		#333 center 25% / cover no-repeat;
}
.npanel__artist-body {
	padding: 1rem;
}
.npanel__artist-name {
	margin: 0;
	font-size: 1rem;
	font-weight: 700;
}
.npanel__pill {
	height: 32px;
	margin-top: 1rem;
	padding: 0 1rem;
	border: 1px solid var(--border-strong, #7c7c7c);
	border-radius: 9999px;
	background: transparent;
	color: var(--foreground);
	font-size: 0.875rem;
	font-weight: 700;
	cursor: pointer;
	transition:
		border-color 100ms ease,
		transform 100ms ease;
}
.npanel__pill:hover {
	border-color: var(--foreground);
	transform: scale(1.04);
}

.npanel__next {
	display: flex;
	align-items: center;
	gap: 0.75rem;
	width: 100%;
	padding: 0.5rem;
	margin: -0.5rem;
	width: calc(100% + 1rem);
	border: none;
	border-radius: 6px;
	background: none;
	color: var(--foreground);
	text-align: left;
	cursor: pointer;
}
.npanel__next:hover {
	background: var(--row-hover);
}
.npanel__next-cover {
	position: relative;
	display: flex;
	align-items: center;
	justify-content: center;
	width: 48px;
	height: 48px;
	flex-shrink: 0;
	overflow: hidden;
	border-radius: 4px;
	background: #333;
	color: var(--muted-foreground);
}
.npanel__next-cover img {
	width: 100%;
	height: 100%;
	object-fit: cover;
}
.npanel__next-play {
	position: absolute;
	inset: 0;
	display: none !important;
	align-items: center;
	justify-content: center;
	background: rgba(0, 0, 0, 0.5);
	color: #fff;
}
.npanel__next:hover .npanel__next-play {
	display: flex !important;
}
.npanel__next-title,
.npanel__next-artist {
	display: block;
	overflow: hidden;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.npanel__next-title {
	font-size: 1rem;
}
.npanel__next-artist {
	font-size: 0.875rem;
	color: var(--muted-foreground);
}
</style>
