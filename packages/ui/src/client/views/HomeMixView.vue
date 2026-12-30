<script setup lang="ts">
// Pagina di un mix della Home: intestazione grande con il titolo e gli artisti, poi
// play, casuale, salva come playlist e l'elenco dei brani.
import { extractCoverColor } from "@/utils/cover-color";
import {
	findHomeMix,
	homeLibraryLoaded,
	libCover,
	libCoverError,
	loadHomeLibrary,
	mixColor,
} from "@/utils/home-library";
import {
	formatBpm,
	formatDuration,
	formatLongDuration,
	heroTitleSize,
	keyName,
	splitArtists,
	type LibTrack,
} from "@/utils/library-common";
import { goToAlbum, goToArtist } from "@/utils/library-nav";
import {
	isCurrent,
	isPlaying,
	play,
	player,
	toggle,
	toggleShuffle,
} from "@/utils/library-player";
import { createPlaylist } from "@/utils/library-playlists";
import { toast } from "@/utils/toasts";
import { computed, onMounted, ref, watch } from "vue";
import { useI18n } from "vue-i18n";
import { useRoute } from "vue-router";

const { t } = useI18n();
const route = useRoute();

onMounted(() => loadHomeLibrary());

const key = computed(() => String(route.params.key || ""));
const mix = computed(() => findHomeMix(key.value));
const tracks = computed<LibTrack[]>(() => mix.value?.tracks || []);

const title = computed(() => mix.value?.label || "");
const artistsLine = computed(() =>
	mix.value ? `${mix.value.artists.join(", ")} ${t("home.mixes.andMore")}` : ""
);
const totalTime = computed(() =>
	formatLongDuration(tracks.value.reduce((s, tr) => s + (tr.duration || 0), 0))
);
const tracksLabel = computed(() =>
	tracks.value.length === 1
		? t("library.oneTrack")
		: t("library.tracksCount", { count: tracks.value.length })
);

/**
 * Colore dell'intestazione: il più vivo tra la foto o le copertine del mosaico; se sono tutte spente (es. in bianco e nero) quello della fascia del mix.
 */
const hero = ref("#3a3a3a");
watch(
	() => mix.value?.key,
	async (_k, _old, onCleanup) => {
		const m = mix.value;
		if (!m) return;
		let stale = false;
		onCleanup(() => (stale = true));
		const band = `color-mix(in srgb, ${mixColor(m.key)} 45%, #1a1a1a)`;
		const sources = (
			m.photo ? [m.photo] : m.covers.map((c) => libCover(c))
		).filter(Boolean) as string[];
		const colors = await Promise.all(
			sources.map((src) => extractCoverColor(src))
		);
		if (stale) return;
		const sat = (c: string | null) =>
			Number(/hsl\(\S+ (\d+)%/.exec(c || "")?.[1] || 0);
		const best = colors.reduce<string | null>(
			(a, c) => (sat(c) > sat(a) ? c : a),
			null
		);
		hero.value = best && sat(best) >= 18 ? best : band;
	},
	{ immediate: true }
);

/** il mix è quello in riproduzione (la coda contiene i suoi brani) */
const mixIsCurrent = computed(
	() =>
		!!player.current &&
		tracks.value.some((tr) => tr.path === player.current!.path) &&
		player.queue.length > 0 &&
		player.queue.every((q) => tracks.value.some((tr) => tr.path === q.path))
);
const mixIsPlaying = computed(() => mixIsCurrent.value && player.playing);

function playAll() {
	if (mixIsCurrent.value) return toggle();
	if (tracks.value.length) play(tracks.value[0], tracks.value);
}
function shufflePlay() {
	if (!player.shuffle) toggleShuffle();
	if (mixIsCurrent.value) return;
	const list = tracks.value;
	if (!list.length) return;
	play(list[Math.floor(Math.random() * list.length)], list);
}
function playTrack(tr: LibTrack) {
	play(tr, tracks.value);
}

async function saveAsPlaylist() {
	if (!tracks.value.length) return;
	try {
		await createPlaylist(
			title.value,
			tracks.value.map((tr) => tr.path)
		);
		toast(t("homeMix.saved", { name: title.value }), "done");
	} catch (e: any) {
		toast(e.message, "error");
	}
}
</script>

<template>
	<div v-if="mix" class="library__album-page hmix" :style="{ '--hero': hero }">
		<div
			class="library__album-head hmix__head"
			:class="{ 'hmix__head--photo': mix.photo }"
			:style="
				mix.photo ? { '--hero-img': `url(&quot;${mix.photo}&quot;)` } : {}
			"
		>
			<div v-if="!mix.photo" class="library__album-cover hmix__cover">
				<div v-if="mix.covers.length >= 4" class="hmix__mosaic">
					<template v-for="c in mix.covers" :key="c">
						<img
							v-if="libCover(c)"
							:src="libCover(c)!"
							alt=""
							@error="libCoverError(c)"
						/>
						<span v-else></span>
					</template>
				</div>
				<img
					v-else-if="libCover(mix.covers[0])"
					:src="libCover(mix.covers[0])!"
					alt=""
					@error="libCoverError(mix.covers[0])"
				/>
				<span
					class="hmix__band"
					:style="{ '--mix-color': mixColor(mix.key) }"
					aria-hidden="true"
				>
					<span class="hmix__band-label">{{ mix.label }}</span>
				</span>
			</div>
			<div class="min-w-0">
				<p class="library__album-label">{{ t("homeMix.kind") }}</p>
				<h1
					class="library__album-title"
					:style="{ fontSize: heroTitleSize(title) }"
				>
					{{ title }}
				</h1>
				<p class="hmix__artists">{{ artistsLine }}</p>
				<p class="library__album-meta">{{ tracksLabel }}, {{ totalTime }}</p>
			</div>
		</div>

		<div class="library__actions">
			<button
				class="play-fab library__actions-play"
				:title="mixIsPlaying ? t('homeMix.pause') : t('home.mixes.play')"
				:aria-label="mixIsPlaying ? t('homeMix.pause') : t('home.mixes.play')"
				@click="playAll"
			>
				<i class="material-icons">{{
					mixIsPlaying ? "pause" : "play_arrow"
				}}</i>
			</button>
			<button
				class="library__actions-icon"
				:class="{ hmix__on: player.shuffle }"
				:title="t('homeMix.shuffle')"
				:aria-label="t('homeMix.shuffle')"
				:aria-pressed="player.shuffle"
				@click="shufflePlay"
			>
				<i class="material-icons">shuffle</i>
			</button>
			<button
				class="library__actions-icon"
				:title="t('homeMix.save')"
				:aria-label="t('homeMix.save')"
				@click="saveAsPlaylist"
			>
				<i class="material-icons">add_circle_outline</i>
			</button>
		</div>

		<table class="sp-tracks hmix__table table">
			<colgroup>
				<col class="sp-w-num" />
				<col />
				<col class="sp-w-album col-album" />
				<col class="sp-w-bpm" />
				<col class="sp-w-key" />
				<col class="sp-w-time" />
			</colgroup>
			<thead>
				<tr>
					<th class="sp-tracks__num">#</th>
					<th>{{ t("library.sortTitle") }}</th>
					<th class="col-album">{{ t("library.album") }}</th>
					<th class="sp-tracks__c">{{ t("library.bpm") }}</th>
					<th class="sp-tracks__c">{{ t("library.key") }}</th>
					<th class="sp-tracks__r" :title="t('library.duration')">
						<i class="material-icons sp-tracks__clock">schedule</i>
					</th>
				</tr>
			</thead>
			<tbody>
				<tr
					v-for="(tr, i) in tracks"
					:key="tr.path"
					class="hmix__row"
					:class="{ 'library__row--current': isCurrent(tr) }"
					@dblclick="playTrack(tr)"
				>
					<td class="sp-tracks__num">
						<span class="hmix__num">{{ i + 1 }}</span>
						<span
							v-if="isPlaying(tr)"
							class="library__eq hmix__eq"
							aria-hidden="true"
							><i /><i /><i /><i
						/></span>
						<button
							class="sp-tracks__play hmix__play"
							:aria-label="
								isPlaying(tr) ? t('homeMix.pause') : t('globals.play_hint')
							"
							@click.stop="playTrack(tr)"
						>
							<i class="material-icons">{{
								isPlaying(tr) ? "pause" : "play_arrow"
							}}</i>
						</button>
					</td>
					<td>
						<div class="sp-title">
							<img
								v-if="libCover(tr.cover_id)"
								:src="libCover(tr.cover_id)!"
								class="sp-title__img"
								loading="lazy"
								alt=""
								@error="libCoverError(tr.cover_id)"
							/>
							<span v-else class="sp-title__img"
								><i class="material-icons">music_note</i></span
							>
							<div class="sp-title__text">
								<span class="sp-title__name">{{
									tr.title || tr.filename
								}}</span>
								<span class="sp-title__sub">
									<template v-for="(a, ai) in splitArtists(tr.artist)" :key="a">
										<span class="sp-link" @click.stop="goToArtist(a)">{{
											a
										}}</span
										><template v-if="ai < splitArtists(tr.artist).length - 1"
											>,
										</template>
									</template>
								</span>
							</div>
						</div>
					</td>
					<td class="col-album">
						<span v-if="tr.album" class="sp-link" @click.stop="goToAlbum(tr)">{{
							tr.album
						}}</span>
					</td>
					<td class="sp-tracks__c">{{ formatBpm(tr.bpm) }}</td>
					<td class="sp-tracks__c">{{ keyName(tr._camelot, "—") }}</td>
					<td class="sp-tracks__r">{{ formatDuration(tr.duration) }}</td>
				</tr>
			</tbody>
		</table>
	</div>

	<div v-else-if="homeLibraryLoaded" class="hmix__missing">
		<i class="material-icons">queue_music</i>
		<p>{{ t("homeMix.missing") }}</p>
	</div>
</template>

<style scoped>
.hmix__head {
	min-height: clamp(300px, 38vh, 440px);
}
/* mix di un artista: la foto occupa l'intestazione */
.hmix__head--photo {
	background:
		linear-gradient(to right, var(--hero) 40%, transparent 75%),
		linear-gradient(to bottom, transparent 55%, rgba(0, 0, 0, 0.35)),
		var(--hero-img) right 25% / 60% auto no-repeat,
		var(--hero);
}
.hmix__cover {
	position: relative;
}
.hmix__mosaic {
	display: grid;
	grid-template-columns: 1fr 1fr;
	width: 100%;
	height: 100%;
}
.hmix__mosaic img,
.hmix__mosaic span {
	width: 100%;
	height: 100%;
	object-fit: cover;
	background: var(--cover-placeholder);
}
.hmix__band {
	position: absolute;
	left: 0;
	right: 0;
	bottom: 10%;
	display: flex;
	align-items: stretch;
	justify-content: space-between;
	padding: 0 6%;
	pointer-events: none;
}
.hmix__band-label,
.hmix__band-label {
	font-size: 0.95rem;
	min-width: 0;
}
.hmix__artists {
	margin: 0 0 0.5rem;
	font-size: 0.875rem;
	font-weight: 700;
	color: #fff;
}
.hmix__on {
	color: var(--primary-ink);
}
.hmix__table {
	margin-top: 0.25rem;
}
.hmix__row:hover td {
	background: var(--hover-row, rgba(255, 255, 255, 0.07));
}
.hmix__row td:first-child {
	border-radius: 4px 0 0 4px;
}
.hmix__row td:last-child {
	border-radius: 0 4px 4px 0;
}
/* "#", numero, play ed equalizzatore centrati sulla stessa colonna */
.hmix__table .sp-tracks__num {
	padding: 0 !important;
	text-align: center;
	line-height: 0;
}
.hmix__num {
	display: inline-block;
	min-width: 20px;
	line-height: 20px;
	vertical-align: middle;
}
.hmix__eq {
	vertical-align: middle;
}
.hmix__play {
	display: none;
	width: 20px;
	height: 20px;
	align-items: center;
	justify-content: center;
	vertical-align: middle;
}
.hmix__play .material-icons {
	font-size: 20px;
	width: 20px;
}
.hmix__row:hover .hmix__num,
.hmix__row:hover .hmix__eq {
	display: none;
}
.hmix__row:hover .hmix__play {
	display: inline-flex;
}
.hmix__row.library__row--current .hmix__num {
	color: var(--primary-ink);
}
.hmix__row.library__row--current:has(.hmix__eq) .hmix__num {
	display: none;
}
.hmix__missing {
	display: flex;
	flex-direction: column;
	align-items: center;
	gap: 0.75rem;
	padding: 6rem 1rem;
	color: var(--muted-foreground);
	text-align: center;
}
.hmix__missing .material-icons {
	font-size: 48px;
}
</style>
