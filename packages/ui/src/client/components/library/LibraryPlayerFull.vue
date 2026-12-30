<script setup lang="ts">
/*
 * Vista "In riproduzione" a schermo intero:
 * sfondo ricavato dalla copertina, in alto da dove si sta ascoltando,
 * in basso a sinistra copertina + titolo grande, a destra il prossimo brano,
 * e la barra dei comandi a tutta larghezza. Dopo qualche secondo senza
 * muovere il mouse i comandi si nascondono (solo mentre la musica suona).
 */
import {
	formatBpm,
	keyLabel,
	keyStyle,
	splitArtists,
} from "@/utils/library-common";
import { useHeroColor } from "@/utils/cover-color";
import { goToAlbum, goToArtist, goToPlaylist } from "@/utils/library-nav";
import {
	next,
	player,
	playIndex,
	prev,
	seek,
	setVolume,
	toggle,
	toggleMute,
	toggleShuffle,
} from "@/utils/library-player";
import { openPlaylistMenu, playlists } from "@/utils/library-playlists";
import { isFavorite, toggleFavorite } from "@/utils/library-favorites";
import { openTrackMenu } from "@/utils/library-track-menu";
import { playingPlaylist } from "@/utils/now-panel";
import { computed, onBeforeUnmount, onMounted, ref, watch } from "vue";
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
const hero = useHeroColor(
	() => cover.value,
	() => player.current?.album || player.current?.title
);

const artists = computed(() => splitArtists(player.current?.artist));
const progress = computed(() =>
	player.duration ? (player.time / player.duration) * 100 : 0
);
const upNext = computed(() =>
	player.queue.slice(player.index + 1, player.index + 30)
);
const nextTrack = computed(() => upNext.value[0] || null);

const source = computed(() => playingPlaylist(player.queue, playlists.list));
const sourceKicker = computed(() =>
	source.value
		? t("library.player.fromPlaylist")
		: player.current?.album
			? t("library.player.fromAlbum")
			: t("library.player.fromLibrary")
);
const sourceName = computed(
	() => source.value?.name || player.current?.album || t("home.chips.library")
);

const titleSize = computed(() => {
	const n = (player.current?.title || player.current?.filename || "").length;
	if (n <= 18) return "clamp(2.5rem, 6vw, 5.5rem)";
	if (n <= 32) return "clamp(2rem, 4.5vw, 4rem)";
	return "clamp(1.75rem, 3.2vw, 3rem)";
});

const volumeIcon = computed(() =>
	player.muted || player.volume === 0
		? "volume_off"
		: player.volume < 0.5
			? "volume_down"
			: "volume_up"
);

function fmt(sec: number): string {
	if (!sec || !Number.isFinite(sec)) return "0:00";
	const s = Math.floor(sec);
	return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
}

function close() {
	player.full = false;
}
function toAlbum() {
	if (!player.current?.album) return;
	close();
	goToAlbum(player.current);
}
function toArtist(name: string) {
	close();
	goToArtist(name);
}
function toSource() {
	if (source.value) {
		close();
		goToPlaylist(source.value.id);
	} else toAlbum();
}

/* comandi che spariscono se il mouse resta fermo */
const idle = ref(false);
let idleTimer: ReturnType<typeof setTimeout> | undefined;
function wake() {
	idle.value = false;
	clearTimeout(idleTimer);
	idleTimer = setTimeout(() => {
		if (player.playing && !player.queueOpen) idle.value = true;
	}, 3500);
}
/* la vista occupa tutto lo schermo, senza la barra della finestra */
let weWentFullscreen = false;
watch(
	() => player.full,
	async (open) => {
		if (open) {
			wake();
			if (!document.fullscreenElement) {
				try {
					await document.documentElement.requestFullscreen();
					weWentFullscreen = true;
				} catch {
					/* schermo intero non disponibile: resta la vista nella finestra */
				}
			}
		} else if (weWentFullscreen) {
			weWentFullscreen = false;
			if (document.fullscreenElement) document.exitFullscreen().catch(() => {});
		}
	}
);
/* Esc può far uscire dallo schermo intero prima che arrivi a noi: chiudiamo anche la vista */
function onFullscreenChange() {
	if (!document.fullscreenElement && weWentFullscreen) {
		weWentFullscreen = false;
		player.full = false;
	}
}

function onKey(e: KeyboardEvent) {
	if (!player.full) return;
	wake();
	const tag = (e.target as HTMLElement)?.tagName;
	if (e.key === "Escape") {
		if (player.queueOpen) player.queueOpen = false;
		else close();
	} else if (e.key === " " && tag !== "INPUT" && tag !== "BUTTON") {
		e.preventDefault();
		toggle();
	}
}
onMounted(() => {
	window.addEventListener("keydown", onKey);
	document.addEventListener("fullscreenchange", onFullscreenChange);
});
onBeforeUnmount(() => {
	window.removeEventListener("keydown", onKey);
	document.removeEventListener("fullscreenchange", onFullscreenChange);
	clearTimeout(idleTimer);
});
</script>

<template>
	<Teleport to="body">
		<Transition name="lfull">
			<div
				v-if="player.full && player.current"
				class="lfull"
				:class="{ 'lfull--idle': idle }"
				:style="{ '--hero': hero }"
				role="dialog"
				aria-modal="true"
				:aria-label="t('library.player.nowPlaying')"
				@mousemove="wake"
				@click="wake"
			>
				<div
					class="lfull__bg"
					:style="cover ? { backgroundImage: `url(${cover})` } : {}"
				></div>
				<div class="lfull__shade"></div>

				<!-- in alto: da dove si sta ascoltando -->
				<header class="lfull__top lfull__fade">
					<button class="lfull__source" @click="toSource">
						<span class="lfull__kicker">{{ sourceKicker }}</span>
						<span class="lfull__source-name">{{ sourceName }}</span>
					</button>
					<button
						class="lfull__btn"
						:title="t('library.player.minimize')"
						:aria-label="t('library.player.minimize')"
						@click="close"
					>
						<i class="material-icons">close_fullscreen</i>
					</button>
				</header>

				<div class="lfull__stage">
					<!-- brano -->
					<div class="lfull__now">
						<div class="lfull__cover" @click="toAlbum">
							<img
								v-if="cover"
								:src="cover"
								alt=""
								@error="coverFailed = true"
							/>
							<i v-else class="material-icons">music_note</i>
						</div>
						<div class="lfull__info">
							<h2
								class="lfull__title"
								:class="{ lfull__link: player.current.album }"
								:style="{ fontSize: titleSize }"
								:title="player.current.title || player.current.filename"
								@click="toAlbum"
							>
								{{ player.current.title || player.current.filename }}
							</h2>
							<p class="lfull__artists">
								<template v-for="(a, i) in artists" :key="a">
									<span class="lfull__link" @click="toArtist(a)">{{ a }}</span
									><template v-if="i < artists.length - 1">, </template>
								</template>
								<span v-if="!artists.length">{{
									t("library.unknownArtist")
								}}</span>
							</p>
							<div class="lfull__badges">
								<span v-if="player.current.bpm" class="lfull__badge"
									>{{ formatBpm(player.current.bpm) }} BPM</span
								>
								<span
									v-if="player.current._camelot"
									class="lfull__badge"
									:style="keyStyle(player.current._camelot)"
								>
									{{ keyLabel(player.current as any) }}
								</span>
								<span
									v-if="player.current.codec"
									class="lfull__badge"
									:class="{ 'lfull__badge--lossless': player.current.lossless }"
								>
									{{ player.current.codec
									}}<template
										v-if="player.current.bitrate && !player.current.lossless"
									>
										· {{ player.current.bitrate }} kbps</template
									>
								</span>
							</div>
						</div>
					</div>

					<!-- prossimo brano -->
					<button
						v-if="nextTrack && !player.queueOpen"
						class="lfull__next lfull__fade"
						@click="playIndex(player.index + 1)"
					>
						<span class="lfull__next-label">{{
							t("library.player.next")
						}}</span>
						<span class="lfull__next-row">
							<img
								v-if="nextTrack.cover_id"
								:src="`rx3-cover://covers/${nextTrack.cover_id}`"
								alt=""
							/>
							<i v-else class="material-icons">music_note</i>
							<span class="min-w-0">
								<span class="lfull__next-title">{{
									nextTrack.title || nextTrack.filename
								}}</span>
								<span class="lfull__next-artist">{{ nextTrack.artist }}</span>
							</span>
						</span>
					</button>

					<!-- coda -->
					<Transition name="lqueue">
						<aside
							v-if="player.queueOpen && upNext.length"
							class="lfull__queue"
						>
							<div class="lfull__queue-head">
								<h3>{{ t("library.player.upNext") }}</h3>
								<button
									class="lfull__btn"
									:title="t('library.player.close')"
									@click="player.queueOpen = false"
								>
									<i class="material-icons">close</i>
								</button>
							</div>
							<ol>
								<li
									v-for="(tr, i) in upNext"
									:key="tr.path"
									@click="playIndex(player.index + 1 + i)"
								>
									<img
										v-if="tr.cover_id"
										:src="`rx3-cover://covers/${tr.cover_id}`"
										alt=""
									/>
									<i v-else class="material-icons">music_note</i>
									<div class="min-w-0">
										<p class="lfull__q-title">{{ tr.title || tr.filename }}</p>
										<p class="lfull__q-artist">{{ tr.artist }}</p>
									</div>
									<span class="lfull__qbpm">{{
										tr.bpm ? formatBpm(tr.bpm) : ""
									}}</span>
								</li>
							</ol>
						</aside>
					</Transition>
				</div>

				<!-- comandi -->
				<footer class="lfull__bar lfull__fade">
					<div class="lfull__seek">
						<span>{{ fmt(player.time) }}</span>
						<input
							type="range"
							min="0"
							:max="player.duration || 0"
							step="0.1"
							:value="player.time"
							:style="{ '--p': progress + '%' }"
							:aria-label="t('library.player.seek')"
							@input="seek(Number(($event.target as HTMLInputElement).value))"
						/>
						<span>{{ fmt(player.duration) }}</span>
					</div>
					<div class="lfull__controls">
						<div class="lfull__side">
							<button
								class="lfull__btn"
								:class="{ 'lfull__btn--fav': isFavorite(player.current) }"
								:title="
									isFavorite(player.current)
										? t('library.menu.unfavorite')
										: t('library.menu.favorite')
								"
								@click="toggleFavorite(player.current)"
							>
								<i class="material-icons">{{
									isFavorite(player.current)
										? "check_circle"
										: "add_circle_outline"
								}}</i>
							</button>
							<button
								class="lfull__btn"
								:title="t('library.playlists.add')"
								@click="openPlaylistMenu($event, [player.current.path])"
							>
								<i class="material-icons">playlist_add</i>
							</button>
						</div>
						<div class="lfull__center">
							<button
								class="lfull__btn"
								:class="{ 'lfull__btn--active': player.shuffle }"
								:title="t('library.player.shuffle')"
								:aria-pressed="player.shuffle"
								@click="toggleShuffle"
							>
								<i class="material-icons">shuffle</i>
							</button>
							<button
								class="lfull__btn lfull__btn--big"
								:title="t('library.player.prev')"
								@click="prev"
							>
								<i class="material-icons">skip_previous</i>
							</button>
							<button
								class="lfull__btn lfull__btn--main"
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
								class="lfull__btn lfull__btn--big"
								:disabled="player.index + 1 >= player.queue.length"
								:title="t('library.player.next')"
								@click="next()"
							>
								<i class="material-icons">skip_next</i>
							</button>
							<button
								class="lfull__btn"
								:class="{ 'lfull__btn--active': player.queueOpen }"
								:disabled="!upNext.length"
								:title="t('library.player.upNext')"
								@click="player.queueOpen = !player.queueOpen"
							>
								<i class="material-icons">queue_music</i>
							</button>
						</div>
						<div class="lfull__side lfull__side--end">
							<button
								class="lfull__btn"
								:title="t('library.menu.more')"
								@click="openTrackMenu($event, player.current, player.queue)"
							>
								<i class="material-icons">more_horiz</i>
							</button>
							<button
								class="lfull__btn"
								:title="t('library.player.mute')"
								@click="toggleMute"
							>
								<i class="material-icons">{{ volumeIcon }}</i>
							</button>
							<input
								class="lfull__volume"
								type="range"
								min="0"
								max="100"
								:value="player.muted ? 0 : Math.round(player.volume * 100)"
								:style="{
									'--p': (player.muted ? 0 : player.volume * 100) + '%',
								}"
								:aria-label="t('library.player.volume')"
								@input="
									setVolume(
										Number(($event.target as HTMLInputElement).value) / 100
									)
								"
							/>
							<button
								class="lfull__btn"
								:title="t('library.player.minimize')"
								@click="close"
							>
								<i class="material-icons">close_fullscreen</i>
							</button>
						</div>
					</div>
				</footer>
			</div>
		</Transition>
	</Teleport>
</template>

<style scoped>
.lfull {
	position: fixed;
	inset: 0;
	z-index: 50;
	display: flex;
	flex-direction: column;
	overflow: hidden;
	/* colori della vista: scuri di base, chiari col tema chiaro (sotto) */
	--lf-fg: #fff;
	--lf-bg-filter: blur(70px) saturate(1.2) brightness(0.6);
	--lf-shade:
		linear-gradient(to bottom, rgba(0, 0, 0, 0.35), transparent 25%),
		linear-gradient(to top, rgba(0, 0, 0, 0.75), rgba(0, 0, 0, 0.1) 55%),
		color-mix(in srgb, var(--hero, #121212) 35%, transparent);
	--lf-tile: rgba(255, 255, 255, 0.08);
	--lf-cover-shadow: 0 8px 40px rgba(0, 0, 0, 0.55);
	--lf-chip: rgba(255, 255, 255, 0.14);
	--lf-glass: rgba(0, 0, 0, 0.3);
	--lf-glass-hover: rgba(0, 0, 0, 0.45);
	--lf-queue: rgba(0, 0, 0, 0.4);
	--lf-hover: rgba(255, 255, 255, 0.1);
	--lf-track: rgba(255, 255, 255, 0.3);
	--lf-main-bg: #fff;
	--lf-main-fg: #000;
	background: var(--hero, #121212);
	color: var(--lf-fg);
}
.lfull--idle {
	cursor: none;
}
.lfull__bg {
	position: absolute;
	inset: -10%;
	background: center / cover no-repeat;
	filter: var(--lf-bg-filter);
	transform: scale(1.1);
}
.lfull__shade {
	position: absolute;
	inset: 0;
	background: var(--lf-shade);
}
.lfull > :not(.lfull__bg):not(.lfull__shade) {
	position: relative;
}
.lfull__fade {
	transition: opacity 400ms ease;
}
.lfull--idle .lfull__fade {
	opacity: 0;
	pointer-events: none;
}

/* in alto */
.lfull__top {
	display: flex;
	align-items: flex-start;
	justify-content: space-between;
	padding: 2rem 2.5rem 0;
}
.lfull__source {
	display: flex;
	flex-direction: column;
	min-width: 0;
	padding: 0;
	border: 0;
	background: none;
	color: var(--lf-fg);
	text-align: left;
	cursor: pointer;
}
.lfull__kicker {
	font-size: 0.75rem;
	font-weight: 700;
	letter-spacing: 0.1em;
	text-transform: uppercase;
	opacity: 0.75;
}
.lfull__source-name {
	max-width: 50vw;
	overflow: hidden;
	font-size: 1rem;
	font-weight: 700;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.lfull__source:hover .lfull__source-name {
	text-decoration: underline;
}

/* centro: brano a sinistra, prossimo/coda a destra */
.lfull__stage {
	flex: 1;
	min-height: 0;
	display: flex;
	align-items: flex-end;
	gap: 2rem;
	padding: 1.5rem 2.5rem 2rem;
}
.lfull__now {
	flex: 1;
	min-width: 0;
	display: flex;
	align-items: flex-end;
	gap: 2rem;
}
.lfull__cover {
	display: flex;
	align-items: center;
	justify-content: center;
	width: clamp(160px, 22vw, 300px);
	aspect-ratio: 1;
	flex-shrink: 0;
	overflow: hidden;
	border-radius: 8px;
	background: var(--lf-tile);
	box-shadow: var(--lf-cover-shadow);
	cursor: pointer;
}
.lfull__cover img {
	width: 100%;
	height: 100%;
	object-fit: cover;
}
.lfull__cover .material-icons {
	font-size: 96px;
	opacity: 0.4;
}
.lfull__info {
	min-width: 0;
	padding-bottom: 0.25rem;
}
.lfull__title {
	margin: 0;
	display: -webkit-box;
	overflow: hidden;
	font-weight: 800;
	letter-spacing: -0.04em;
	line-height: 1.05;
	-webkit-box-orient: vertical;
	-webkit-line-clamp: 2;
}
.lfull__artists {
	margin: 0.75rem 0 0;
	overflow: hidden;
	font-size: clamp(1rem, 1.6vw, 1.5rem);
	font-weight: 700;
	opacity: 0.85;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.lfull__link {
	cursor: pointer;
}
.lfull__link:hover {
	text-decoration: underline;
}
.lfull__badges {
	display: flex;
	flex-wrap: wrap;
	gap: 0.5rem;
	margin-top: 1rem;
}
.lfull__badge {
	padding: 0.2rem 0.6rem;
	border-radius: 9999px;
	background: var(--lf-chip);
	font-size: 0.8125rem;
	font-weight: 700;
}
.lfull__badge--lossless {
	background: var(--primary-color);
	color: #000;
}

.lfull__next {
	display: flex;
	flex-direction: column;
	gap: 0.5rem;
	width: 300px;
	flex-shrink: 0;
	padding: 0.75rem;
	border: 0;
	border-radius: 8px;
	background: var(--lf-glass);
	color: var(--lf-fg);
	text-align: left;
	cursor: pointer;
	backdrop-filter: blur(8px);
}
.lfull__next:hover {
	background: var(--lf-glass-hover);
}
.lfull__next-label {
	font-size: 0.75rem;
	font-weight: 700;
	letter-spacing: 0.1em;
	text-transform: uppercase;
	opacity: 0.75;
}
.lfull__next-row {
	display: flex;
	align-items: center;
	gap: 0.75rem;
}
.lfull__next-row img,
.lfull__next-row > .material-icons {
	width: 48px;
	height: 48px;
	flex-shrink: 0;
	border-radius: 4px;
	object-fit: cover;
}
.lfull__next-row > .material-icons {
	display: flex;
	align-items: center;
	justify-content: center;
	background: var(--lf-tile);
}
.lfull__next-title,
.lfull__next-artist {
	display: block;
	overflow: hidden;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.lfull__next-title {
	font-weight: 700;
}
.lfull__next-artist {
	font-size: 0.875rem;
	opacity: 0.75;
}

/* coda */
.lfull__queue {
	display: flex;
	flex-direction: column;
	align-self: stretch;
	width: 360px;
	flex-shrink: 0;
	min-height: 0;
	padding: 1rem;
	border-radius: 8px;
	background: var(--lf-queue);
	backdrop-filter: blur(12px);
}
.lfull__queue-head {
	display: flex;
	align-items: center;
	justify-content: space-between;
	margin-bottom: 0.5rem;
}
.lfull__queue-head h3 {
	margin: 0;
	font-size: 1rem;
	font-weight: 700;
}
.lfull__queue ol {
	flex: 1;
	min-height: 0;
	margin: 0;
	padding: 0;
	overflow-y: auto;
	list-style: none;
}
.lfull__queue li {
	display: flex;
	align-items: center;
	gap: 0.75rem;
	padding: 0.4rem 0.5rem;
	border-radius: 4px;
	cursor: pointer;
}
.lfull__queue li:hover {
	background: var(--lf-hover);
}
.lfull__queue li img,
.lfull__queue li > .material-icons {
	width: 40px;
	height: 40px;
	flex-shrink: 0;
	border-radius: 4px;
	object-fit: cover;
}
.lfull__queue li > .material-icons {
	display: flex;
	align-items: center;
	justify-content: center;
	background: var(--lf-tile);
}
.lfull__queue li > .min-w-0 {
	flex: 1;
}
.lfull__q-title,
.lfull__q-artist {
	margin: 0;
	overflow: hidden;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.lfull__q-title {
	font-size: 0.9375rem;
}
.lfull__q-artist {
	font-size: 0.8125rem;
	opacity: 0.7;
}
.lfull__qbpm {
	font-size: 0.75rem;
	font-variant-numeric: tabular-nums;
	opacity: 0.7;
}

/* barra comandi */
.lfull__bar {
	padding: 0 2.5rem 1.5rem;
}
.lfull__seek {
	display: flex;
	align-items: center;
	gap: 0.75rem;
	font-size: 0.75rem;
	font-variant-numeric: tabular-nums;
	opacity: 0.9;
}
.lfull__seek input,
.lfull__volume {
	height: 4px;
	padding: 0;
	border-radius: 2px;
	background: linear-gradient(
		to right,
		var(--lf-fg) 0,
		var(--lf-fg) var(--p, 0%),
		var(--lf-track) var(--p, 0%)
	);
	cursor: pointer;
	-webkit-appearance: none;
	appearance: none;
}
.lfull__seek input {
	flex: 1;
}
.lfull__seek input:hover,
.lfull__volume:hover {
	background: linear-gradient(
		to right,
		var(--primary-color) 0,
		var(--primary-color) var(--p, 0%),
		var(--lf-track) var(--p, 0%)
	);
}
.lfull__seek input::-webkit-slider-thumb,
.lfull__volume::-webkit-slider-thumb {
	width: 12px;
	height: 12px;
	border-radius: 50%;
	background: var(--lf-fg);
	opacity: 0;
	-webkit-appearance: none;
}
.lfull__seek input:hover::-webkit-slider-thumb,
.lfull__volume:hover::-webkit-slider-thumb {
	opacity: 1;
}
.lfull__volume {
	width: 110px;
}
.lfull__controls {
	display: grid;
	grid-template-columns: 1fr auto 1fr;
	align-items: center;
	margin-top: 0.75rem;
}
.lfull__side,
.lfull__center {
	display: flex;
	align-items: center;
	gap: 0.75rem;
}
.lfull__center {
	gap: 1.25rem;
}
.lfull__side--end {
	justify-content: flex-end;
}
.lfull__btn {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 2.5rem;
	height: 2.5rem;
	padding: 0;
	border: 0;
	border-radius: 9999px;
	background: none;
	color: var(--lf-fg);
	cursor: pointer;
	opacity: 0.8;
	transition:
		opacity 100ms ease,
		transform 100ms ease;
}
.lfull__btn:hover:not([disabled]) {
	opacity: 1;
	transform: scale(1.06);
}
.lfull__btn[disabled] {
	opacity: 0.3;
	cursor: default;
}
.lfull__btn--big .material-icons {
	font-size: 32px;
}
.lfull__btn--main {
	width: 3.5rem;
	height: 3.5rem;
	background: var(--lf-main-bg);
	color: var(--lf-main-fg);
	opacity: 1;
}
.lfull__btn--main .material-icons {
	font-size: 34px;
}
.lfull__btn--active,
.lfull__btn--fav {
	color: var(--primary-ink);
	opacity: 1;
}

@media (max-width: 900px) {
	.lfull__next {
		display: none;
	}
	.lfull__now {
		flex-direction: column;
		align-items: flex-start;
	}
	.lfull__volume {
		display: none;
	}
}

.lfull-enter-active,
.lfull-leave-active {
	transition:
		opacity 250ms ease,
		transform 250ms ease;
}
.lfull-enter-from,
.lfull-leave-to {
	opacity: 0;
	transform: translateY(24px);
}
.lqueue-enter-active,
.lqueue-leave-active {
	transition:
		opacity 200ms ease,
		transform 200ms ease;
}
.lqueue-enter-from,
.lqueue-leave-to {
	opacity: 0;
	transform: translateX(24px);
}
@media (prefers-reduced-motion: reduce) {
	.lfull-enter-active,
	.lfull-leave-active,
	.lqueue-enter-active,
	.lqueue-leave-active,
	.lfull__fade {
		transition: none;
	}
}
</style>

<style>
/* Tema chiaro della vista a schermo intero (fuori dallo scoped: dipende da <html>) */
:root[data-theme="light"] .lfull {
	--lf-fg: #121212;
	--lf-bg-filter: blur(70px) saturate(1.4) brightness(1.1);
	--lf-shade:
		linear-gradient(to bottom, rgba(255, 255, 255, 0.45), transparent 30%),
		linear-gradient(
			to top,
			rgba(255, 255, 255, 0.92),
			rgba(255, 255, 255, 0.5) 55%
		),
		color-mix(in srgb, var(--hero, #ffffff) 12%, rgba(255, 255, 255, 0.45));
	--lf-tile: rgba(0, 0, 0, 0.06);
	--lf-cover-shadow: 0 8px 32px rgba(0, 0, 0, 0.22);
	--lf-chip: rgba(0, 0, 0, 0.08);
	--lf-glass: rgba(255, 255, 255, 0.6);
	--lf-glass-hover: rgba(255, 255, 255, 0.8);
	--lf-queue: rgba(255, 255, 255, 0.65);
	--lf-hover: rgba(0, 0, 0, 0.06);
	--lf-track: rgba(0, 0, 0, 0.2);
	--lf-main-bg: #121212;
	--lf-main-fg: #fff;
	background: color-mix(in srgb, var(--hero, #ffffff) 20%, #ffffff);
}
</style>
