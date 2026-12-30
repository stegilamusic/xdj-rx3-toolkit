<script setup lang="ts">
import { useHeroColor } from "@/utils/cover-color";
import {
	camelotOrder,
	coverSrc,
	formatBpm,
	formatDuration,
	formatLongDuration,
	heroTitleSize,
	keyLabel,
	onCoverError,
	type LibTrack,
} from "@/utils/library-common";
import { isCurrent, isPlaying, play } from "@/utils/library-player";
import {
	addToPlaylist,
	clearPlaylistCover,
	createPlaylist,
	deletePlaylist,
	exportPlaylist,
	exportRekordboxXml,
	loadPlaylists,
	openFolder,
	playlists,
	renamePlaylist,
	selectPlaylistFolder,
	setPlaylistCover,
	setPlaylistTracks,
	type Playlist,
} from "@/utils/library-playlists";
import { toast } from "@/utils/toasts";
import { confirmDialog } from "@/utils/confirm";
import {
	genreFromName,
	suggestTracks,
	topGenres,
	type SuggestReason,
} from "@/utils/playlist-suggest";
import TrackActions from "./TrackActions.vue";
import { rememberPage } from "@/utils/home-history";
import { computed, nextTick, onMounted, ref, watch } from "vue";
import { useI18n } from "vue-i18n";

const props = defineProps<{ tracks: LibTrack[] }>();
const emit = defineEmits<{
	(e: "info", track: LibTrack): void;
	(e: "opened", open: boolean): void;
}>();

const { t } = useI18n();

const openedId = ref<number | null>(null);
const creating = ref(false);
const newName = ref("");
const renaming = ref(false);
const renameValue = ref("");
const exporting = ref(false);
const nameInput = ref<HTMLInputElement | null>(null);
const renameInput = ref<HTMLInputElement | null>(null);

const byPath = computed(() => new Map(props.tracks.map((tr) => [tr.path, tr])));

function tracksOf(pl: Playlist): LibTrack[] {
	return pl.paths.map((p) => byPath.value.get(p)).filter(Boolean) as LibTrack[];
}

function mosaic(pl: Playlist): (string | null)[] {
	const covers: string[] = [];
	for (const tr of tracksOf(pl)) {
		const src = coverSrc(tr);
		if (src && !covers.includes(src)) covers.push(src);
		if (covers.length === 4) break;
	}
	return covers.length >= 4 ? covers : covers.length ? [covers[0]] : [null];
}

/** Copertina scelta dall'utente, se impostata (prevale sempre sul mosaico automatico). */
function customCover(pl: Playlist): string | null {
	return pl.cover_id ? `rx3-cover://covers/${pl.cover_id}` : null;
}

const pickingCover = ref(false);
async function pickCover(pl: Playlist) {
	if (pickingCover.value) return;
	pickingCover.value = true;
	try {
		await setPlaylistCover(pl.id);
	} catch (e: any) {
		toast(e.message, "error");
	} finally {
		pickingCover.value = false;
	}
}
async function removeCover(pl: Playlist) {
	await clearPlaylistCover(pl.id);
}

// ---------- "Cerchiamo qualcosa per la tua playlist" ----------
const findOpen = ref(false);
const findQuery = ref("");
const findResults = computed(() => {
	const q = findQuery.value.trim().toLowerCase();
	if (!q || !opened.value) return [];
	const inside = new Set(opened.value.paths);
	return props.tracks
		.filter(
			(tr) =>
				!inside.has(tr.path) &&
				[tr.title, tr.artist, tr.album, tr.filename].some((v) =>
					v?.toLowerCase().includes(q)
				)
		)
		.slice(0, 10);
});
async function addFound(tr: LibTrack) {
	if (!opened.value) return;
	try {
		await addToPlaylist(opened.value.id, [tr.path]);
	} catch (e: any) {
		toast(e.message, "error");
	}
}

// ---------- Consigliati: brani simili per BPM, tonalità, genere e artisti ----------
// Nessun filtro da scegliere: BPM e tonalità vengono dai brani già nella playlist.
const REC_PAGE = 10;
const recPage = ref(0);
// playlist vuota: se il nome contiene un genere della libreria, quei brani vengono prima
const recNameGenre = computed(() =>
	opened.value
		? genreFromName(opened.value.name, topGenres(props.tracks, 50))
		: null
);
const recAll = computed(() => {
	if (!opened.value) return [];
	return suggestTracks(
		openedTracks.value,
		props.tracks,
		{},
		50,
		recNameGenre.value
	);
});
const recPages = computed(() =>
	Math.max(1, Math.ceil(recAll.value.length / REC_PAGE))
);
const recShown = computed(() => {
	const page = recPage.value % recPages.value;
	return recAll.value.slice(page * REC_PAGE, (page + 1) * REC_PAGE);
});
watch(openedId, () => (recPage.value = 0));

function reasonsText(reasons: SuggestReason[]) {
	return reasons.map((r) => t(`library.playlists.recReason.${r}`)).join(" · ");
}
function playSuggestion(tr: LibTrack) {
	play(tr as any, recShown.value.map((s) => s.track) as any);
}

function duration(pl: Playlist) {
	return tracksOf(pl).reduce((s, tr) => s + (tr.duration || 0), 0);
}

function tracksLabel(n: number) {
	return n === 1
		? t("library.oneTrack")
		: t("library.tracksCount", { count: n });
}

const opened = computed(
	() => playlists.list.find((p) => p.id === openedId.value) || null
);
const openedTracks = computed(() =>
	opened.value ? tracksOf(opened.value) : []
);
const openedHero = useHeroColor(
	() =>
		opened.value ? customCover(opened.value) || mosaic(opened.value)[0] : null,
	() => opened.value?.name
);
const missingCount = computed(() =>
	opened.value ? opened.value.paths.length - openedTracks.value.length : 0
);

function open(pl: Playlist) {
	rememberPage({
		kind: "playlist",
		id: String(pl.id),
		title: pl.name,
		image: customCover(pl) || mosaic(pl).find(Boolean) || null,
	});
	openedId.value = pl.id;
	renaming.value = false;
	emit("opened", true);
	document.getElementById("content")?.scrollTo(0, 0);
}
function close() {
	openedId.value = null;
	emit("opened", false);
}
defineExpose({
	close,
	openById(id: number) {
		const pl = playlists.list.find((p) => p.id === id);
		if (pl) open(pl);
	},
});

async function startCreate() {
	creating.value = true;
	await nextTick();
	nameInput.value?.focus();
}
async function confirmCreate() {
	const name = newName.value.trim();
	if (!name) return;
	try {
		const pl = await createPlaylist(name);
		creating.value = false;
		newName.value = "";
		open(pl);
	} catch (e: any) {
		toast(e.message, "error");
	}
}

async function startRename() {
	if (!opened.value) return;
	renameValue.value = opened.value.name;
	renaming.value = true;
	await nextTick();
	renameInput.value?.select();
}
async function confirmRename() {
	if (opened.value && renameValue.value.trim())
		await renamePlaylist(opened.value.id, renameValue.value.trim());
	renaming.value = false;
}

async function remove() {
	if (!opened.value) return;
	if (
		!(await confirmDialog(
			t("library.playlists.deleteConfirm", { name: opened.value.name })
		))
	)
		return;
	await deletePlaylist(opened.value.id);
	close();
}

async function removeTrack(tr: LibTrack) {
	if (!opened.value) return;
	await setPlaylistTracks(
		opened.value.id,
		opened.value.paths.filter((p) => p !== tr.path)
	);
}

async function sortBy(kind: string) {
	if (!opened.value || !kind) return;
	const list = [...openedTracks.value];
	const collator = new Intl.Collator(undefined, {
		sensitivity: "base",
		numeric: true,
	});
	if (kind === "bpm") list.sort((a, b) => (a.bpm || 999) - (b.bpm || 999));
	if (kind === "key")
		list.sort(
			(a, b) =>
				camelotOrder(a._camelot) - camelotOrder(b._camelot) ||
				(a.bpm || 0) - (b.bpm || 0)
		);
	if (kind === "artist")
		list.sort((a, b) => collator.compare(a.artist || "", b.artist || ""));
	if (kind === "title")
		list.sort((a, b) => collator.compare(a.title || "", b.title || ""));
	const missing = opened.value.paths.filter((p) => !byPath.value.has(p));
	await setPlaylistTracks(opened.value.id, [
		...list.map((tr) => tr.path),
		...missing,
	]);
}

async function doExport() {
	if (!opened.value || exporting.value) return;
	exporting.value = true;
	toast(t("library.playlists.exporting"), "loading", false, "pl-export");
	try {
		const r = await exportPlaylist(opened.value.id);
		if (!r) {
			toast(t("library.playlists.noFolder"), "warning", true, "pl-export");
			return;
		}
		toast(
			t("library.playlists.exported", {
				copied: r.copied,
				skipped: r.skipped,
				removed: r.removed,
			}) +
				(r.missing.length
					? " " + t("library.playlists.missing", { count: r.missing.length })
					: ""),
			"done",
			true,
			"pl-export"
		);
	} catch (e: any) {
		toast(e.message, "error", true, "pl-export");
	} finally {
		exporting.value = false;
	}
}

async function doExportRekordbox() {
	if (exporting.value) return;
	exporting.value = true;
	try {
		// prima la scelta della cartella, così il messaggio "in corso" non resta
		// sotto la finestra di selezione
		if (!playlists.folder && !(await selectPlaylistFolder())) {
			toast(t("library.playlists.noFolder"), "warning", true, "pl-export");
			return;
		}
		toast(
			t("library.playlists.rekordboxExporting"),
			"loading",
			false,
			"pl-export"
		);
		const r = await exportRekordboxXml();
		if (!r) return;
		toast(
			t("library.playlists.rekordboxExported", {
				playlists: r.playlists,
				tracks: r.tracks,
			}) +
				(r.missing.length
					? " " + t("library.playlists.missing", { count: r.missing.length })
					: ""),
			"done",
			true,
			"pl-export"
		);
	} catch (e: any) {
		toast(e.message, "error", true, "pl-export");
	} finally {
		exporting.value = false;
	}
}

async function changeFolder() {
	await selectPlaylistFolder();
}

// ---------- riordino a trascinamento ----------
const dragFrom = ref<number | null>(null);
const dragOver = ref<number | null>(null);
function onDragStart(i: number, e: DragEvent) {
	dragFrom.value = i;
	e.dataTransfer?.setData("text/plain", String(i));
	if (e.dataTransfer) e.dataTransfer.effectAllowed = "move";
}
async function onDrop(i: number) {
	const from = dragFrom.value;
	dragFrom.value = null;
	dragOver.value = null;
	if (!opened.value || from == null || from === i) return;
	const list = openedTracks.value.map((tr) => tr.path);
	const [moved] = list.splice(from, 1);
	list.splice(i, 0, moved);
	const missing = opened.value.paths.filter((p) => !byPath.value.has(p));
	await setPlaylistTracks(opened.value.id, [...list, ...missing]);
}

function playPlaylist(pl: Playlist) {
	const list = tracksOf(pl);
	const first = list.find((tr) => tr.id);
	if (first) play(first as any, list as any);
}

function playAll(from?: LibTrack) {
	const first = from || openedTracks.value.find((tr) => tr.id);
	if (first) play(first as any, openedTracks.value as any);
}

onMounted(() => loadPlaylists().catch((e) => toast(e.message, "error")));
</script>

<template>
	<!-- elenco playlist -->
	<div v-if="!opened">
		<div class="pls__bar mb-6">
			<form v-if="creating" class="flex gap-2" @submit.prevent="confirmCreate">
				<input
					ref="nameInput"
					v-model="newName"
					type="text"
					class="pls__name-input"
					:placeholder="t('library.playlists.namePlaceholder')"
					@keydown.esc="creating = false"
				/>
				<button
					class="btn btn-primary pls__btn"
					type="submit"
					:disabled="!newName.trim()"
				>
					{{ t("library.playlists.create") }}
				</button>
				<button
					class="btn btn-flat pls__btn pls__btn--outline"
					type="button"
					@click="creating = false"
				>
					{{ t("library.playlists.cancel") }}
				</button>
			</form>
			<div v-else class="pls__actions">
				<button class="btn btn-primary pls__btn" @click="startCreate">
					<i class="material-icons">add</i>
					{{ t("library.playlists.new") }}
				</button>
				<button
					class="btn btn-flat pls__btn pls__btn--outline"
					:disabled="exporting || !playlists.list.length"
					:title="t('library.playlists.rekordboxHint')"
					@click="doExportRekordbox"
				>
					<i class="material-icons">queue_music</i>
					{{ t("library.playlists.rekordbox") }}
				</button>
			</div>

			<p class="secondary-text pls__folder">
				<i class="material-icons" style="font-size: 16px"
					>drive_folder_upload</i
				>
				<span>{{ t("library.playlists.exportFolder") }}:</span>
				<b class="truncate" :title="playlists.folder || ''">{{
					playlists.folder || t("library.playlists.notSet")
				}}</b>
				<button class="btn btn-flat pls__link" @click="changeFolder">
					{{ t("library.changeFolder") }}
				</button>
			</p>
		</div>

		<p v-if="!playlists.list.length" class="secondary-text mt-10 text-center">
			{{ t("library.playlists.empty") }}
		</p>

		<div class="release-grid">
			<div
				v-for="pl in playlists.list"
				:key="pl.id"
				class="release library__card"
			>
				<div v-if="customCover(pl)" class="pls__mosaic" @click="open(pl)">
					<img :src="customCover(pl)!" alt="" loading="lazy" />
					<button
						class="pls__play"
						:title="t('library.playAlbum')"
						@click.stop="playPlaylist(pl)"
					>
						<i class="material-icons">play_arrow</i>
					</button>
				</div>
				<div
					v-else
					class="pls__mosaic"
					:class="{ 'pls__mosaic--4': mosaic(pl).length === 4 }"
					@click="open(pl)"
				>
					<template v-for="(src, i) in mosaic(pl)" :key="i">
						<img v-if="src" :src="src" alt="" loading="lazy" />
						<div v-else class="pls__mosaic-empty">
							<i class="material-icons">queue_music</i>
						</div>
					</template>
					<button
						class="pls__play"
						:title="t('library.playAlbum')"
						@click.stop="playPlaylist(pl)"
					>
						<i class="material-icons">play_arrow</i>
					</button>
				</div>
				<p
					class="primary-text cursor-pointer truncate font-bold"
					@click="open(pl)"
				>
					{{ pl.name }}
				</p>
				<p class="secondary-text">
					{{ tracksLabel(pl.paths.length) }} ·
					{{ formatLongDuration(duration(pl)) }}
				</p>
			</div>
		</div>
	</div>

	<!-- pagina playlist -->
	<!-- si chiude con la freccia indietro in alto a sinistra (vedi utils/back-nav) -->
	<div v-else class="library__album-page" :style="{ '--hero': openedHero }">
		<div class="library__album-head">
			<div class="pls__cover-wrap">
				<div v-if="customCover(opened)" class="pls__mosaic pls__mosaic--big">
					<img :src="customCover(opened)!" alt="" />
				</div>
				<div
					v-else
					class="pls__mosaic pls__mosaic--big"
					:class="{ 'pls__mosaic--4': mosaic(opened).length === 4 }"
				>
					<template v-for="(src, i) in mosaic(opened)" :key="i">
						<img v-if="src" :src="src" alt="" />
						<div v-else class="pls__mosaic-empty">
							<i class="material-icons">queue_music</i>
						</div>
					</template>
				</div>
				<!-- tutta la copertina è il pulsante "Scegli foto" -->
				<button
					class="pls__cover-pick"
					:disabled="pickingCover"
					:title="t('library.playlists.coverHint')"
					@click="pickCover(opened)"
				>
					<i class="material-icons">edit</i>
					<span>{{ t("library.playlists.chooseCover") }}</span>
				</button>
				<div class="pls__cover-actions">
					<button
						v-if="customCover(opened)"
						class="pls__cover-btn"
						:title="t('library.playlists.coverRemove')"
						@click="removeCover(opened)"
					>
						<i class="material-icons">close</i>
					</button>
				</div>
			</div>
			<div class="min-w-0">
				<p class="library__album-label">{{ t("library.playlists.label") }}</p>
				<form
					v-if="renaming"
					class="mb-2 flex gap-2"
					@submit.prevent="confirmRename"
				>
					<input
						ref="renameInput"
						v-model="renameValue"
						type="text"
						class="pls__name-input"
						@keydown.esc="renaming = false"
					/>
					<button class="btn btn-primary pls__btn" type="submit">OK</button>
				</form>
				<h2
					v-else
					class="library__album-title pls__title"
					:style="{ fontSize: heroTitleSize(opened.name) }"
					:title="t('library.playlists.rename')"
					@click="startRename"
				>
					{{ opened.name }} <i class="material-icons pls__edit">edit</i>
				</h2>
				<p class="library__album-meta">
					{{ tracksLabel(openedTracks.length)
					}}<template v-if="openedTracks.length">
						· {{ formatLongDuration(duration(opened)) }}</template
					>
					<template v-if="missingCount">
						·
						{{
							t("library.playlists.missing", { count: missingCount })
						}}</template
					>
				</p>
				<p v-if="opened.exported" class="secondary-text text-xs">
					{{
						t("library.playlists.lastExport", {
							date: new Date(opened.exported.at * 1000).toLocaleString(),
						})
					}}
					<button
						class="btn btn-flat pls__link"
						@click="openFolder(opened.exported.folder)"
					>
						{{ t("library.playlists.openFolder") }}
					</button>
				</p>
			</div>
		</div>

		<div class="library__actions">
			<button
				class="play-fab library__actions-play"
				:disabled="!openedTracks.length"
				:title="t('library.playAlbum')"
				:aria-label="t('library.playAlbum')"
				@click="playAll()"
			>
				<i class="material-icons">play_arrow</i>
			</button>
			<button
				class="library__actions-pill"
				:disabled="exporting || !openedTracks.length"
				@click="doExport"
			>
				<i class="material-icons">drive_folder_upload</i
				>{{ t("library.playlists.export") }}
			</button>
			<select
				class="pls__sort library__actions-sort"
				:value="''"
				@change="
					sortBy(($event.target as HTMLSelectElement).value);
					($event.target as HTMLSelectElement).value = '';
				"
			>
				<option value="">{{ t("library.playlists.sortBy") }}</option>
				<option value="bpm">{{ t("library.bpm") }}</option>
				<option value="key">{{ t("library.key") }}</option>
				<option value="artist">{{ t("library.artist") }}</option>
				<option value="title">{{ t("library.sortTitle") }}</option>
			</select>
			<button
				class="library__actions-icon pls__delete"
				:title="t('library.playlists.delete')"
				:aria-label="t('library.playlists.delete')"
				@click="remove"
			>
				<i class="material-icons">delete_outline</i>
			</button>
		</div>

		<table
			v-if="openedTracks.length"
			class="table--tracklist library__album-tracks table"
		>
			<thead>
				<tr>
					<th></th>
					<th class="table__cell--center">#</th>
					<th class="table__cell--left">{{ t("library.sortTitle") }}</th>
					<th class="table__cell--center">{{ t("library.bpm") }}</th>
					<th class="table__cell--center">{{ t("library.key") }}</th>
					<th class="table__cell--center">
						<i
							class="material-icons"
							style="font-size: 18px; vertical-align: middle"
							>timer</i
						>
					</th>
					<th class="table__cell--center">{{ t("library.format") }}</th>
					<th></th>
				</tr>
			</thead>
			<tbody>
				<tr
					v-for="(track, i) in openedTracks"
					:key="track.path"
					class="library__row library__row--clickable"
					:class="{
						'library__row--current': isCurrent(track as any),
						'pls__row--over': dragOver === i,
					}"
					:title="track.path"
					draggable="true"
					@dragstart="onDragStart(i, $event)"
					@dragover.prevent="dragOver = i"
					@dragleave="dragOver = null"
					@drop.prevent="onDrop(i)"
					@click="playAll(track)"
					@dblclick.stop="emit('info', track)"
				>
					<td class="pls__handle" :title="t('library.playlists.drag')">
						<i class="material-icons">drag_indicator</i>
					</td>
					<td class="library__num">
						<span class="library__num-text">{{ i + 1 }}</span>
						<span
							v-if="isPlaying(track as any)"
							class="library__eq"
							aria-hidden="true"
							><i /><i /><i /><i
						/></span>
						<i class="material-icons library__num-play">{{
							isPlaying(track as any) ? "pause" : "play_arrow"
						}}</i>
					</td>
					<td class="library__cell">
						<div class="flex items-center gap-3">
							<img
								v-if="coverSrc(track)"
								:src="coverSrc(track)!"
								class="library__thumb"
								alt=""
								@error="onCoverError(track)"
							/>
							<div class="min-w-0">
								<b class="block truncate">{{
									track.title || track.filename
								}}</b>
								<span class="block truncate text-xs opacity-70">{{
									track.artist
								}}</span>
							</div>
						</div>
					</td>
					<td class="table__cell--center">{{ formatBpm(track.bpm) }}</td>
					<td class="table__cell--center">
						<!-- in grigio come il resto della riga: niente colore della ruota Camelot -->
						<span v-if="track._camelot" class="library__badge">{{
							keyLabel(track)
						}}</span>
						<span v-else>—</span>
					</td>
					<td class="table__cell--center">
						{{ formatDuration(track.duration) }}
					</td>
					<td class="table__cell--center">
						<span
							class="library__badge"
							:class="{ 'library__badge--lossless': track.lossless }"
							>{{ track.codec }}</span
						>
					</td>
					<td>
						<div class="flex justify-end gap-1">
							<TrackActions
								:track="track as any"
								:queue="openedTracks as any"
							/>
							<button
								class="library__row-btn"
								:title="t('library.playlists.removeTrack')"
								@click.stop="removeTrack(track)"
							>
								<i class="material-icons" style="font-size: 20px"
									>remove_circle_outline</i
								>
							</button>
						</div>
					</td>
				</tr>
			</tbody>
		</table>

		<!-- cerca nella libreria e aggiungi alla playlist -->
		<section class="pls-find">
			<template v-if="openedTracks.length && !findOpen">
				<button class="pls-find__more" @click="findOpen = true">
					{{ t("library.playlists.findMore") }}
				</button>
			</template>
			<template v-else>
				<div class="pls-find__head">
					<h3 class="pls-find__title">
						{{ t("library.playlists.findTitle") }}
					</h3>
					<button
						v-if="openedTracks.length"
						class="pls-find__close"
						:aria-label="t('library.info.close')"
						@click="findOpen = false"
					>
						<i class="material-icons">close</i>
					</button>
				</div>
				<label class="pls-find__search">
					<i class="material-icons">search</i>
					<input
						v-model="findQuery"
						type="search"
						:placeholder="t('library.playlists.findPlaceholder')"
						:aria-label="t('library.playlists.findPlaceholder')"
					/>
				</label>
				<ul v-if="findResults.length" class="pls-find__list">
					<li v-for="tr in findResults" :key="tr.path" class="pls-find__row">
						<img
							v-if="coverSrc(tr)"
							:src="coverSrc(tr)!"
							class="pls-find__img"
							alt=""
							loading="lazy"
						/>
						<span v-else class="pls-find__img"></span>
						<span class="pls-find__text">
							<span class="pls-find__name">{{ tr.title || tr.filename }}</span>
							<span class="pls-find__sub">{{ tr.artist }}</span>
						</span>
						<span class="pls-find__album">{{ tr.album }}</span>
						<button class="pls-find__add" @click="addFound(tr)">
							{{ t("library.playlists.add") }}
						</button>
					</li>
				</ul>
				<p v-else-if="findQuery.trim()" class="pls-find__none">
					{{ t("library.noResults") }}
				</p>
			</template>
		</section>

		<!-- Consigliati: brani simili a quelli della playlist, scelti in automatico -->
		<section class="pls-rec">
			<div class="pls-rec__head">
				<div class="min-w-0">
					<h3 class="pls-rec__title">{{ t("library.playlists.recTitle") }}</h3>
					<p class="pls-rec__sub">
						{{
							openedTracks.length
								? t("library.playlists.recBased")
								: t("library.playlists.recEmpty")
						}}
					</p>
				</div>
				<button v-if="recPages > 1" class="pls-rec__refresh" @click="recPage++">
					<i class="material-icons">refresh</i>
					{{ t("library.playlists.recRefresh") }}
				</button>
			</div>

			<ul v-if="recShown.length" class="pls-find__list">
				<!-- intestazione: BPM e tonalità hanno ciascuna la propria colonna -->
				<li class="pls-rec__row pls-rec__header" aria-hidden="true">
					<span></span>
					<span>{{ t("library.sortTitle") }}</span>
					<span>{{ t("library.info.genre") }}</span>
					<span class="pls-rec__col">{{ t("library.bpm") }}</span>
					<span class="pls-rec__col">{{ t("library.key") }}</span>
					<span></span>
				</li>
				<li
					v-for="s in recShown"
					:key="s.track.path"
					class="pls-find__row pls-rec__row"
					:class="{ 'library__row--current': isCurrent(s.track as any) }"
				>
					<button
						class="pls-rec__cover"
						:aria-label="t('library.playlists.recPlay')"
						:title="t('library.playlists.recPlay')"
						@click="playSuggestion(s.track)"
					>
						<img
							v-if="coverSrc(s.track)"
							:src="coverSrc(s.track)!"
							class="pls-find__img"
							alt=""
							loading="lazy"
							@error="onCoverError(s.track)"
						/>
						<span v-else class="pls-find__img"></span>
						<i class="material-icons">{{
							isPlaying(s.track as any) ? "pause" : "play_arrow"
						}}</i>
					</button>
					<span class="pls-find__text">
						<span class="pls-find__name">{{
							s.track.title || s.track.filename
						}}</span>
						<span class="pls-find__sub">{{ s.track.artist }}</span>
					</span>
					<span class="pls-find__text">
						<span class="pls-find__sub">{{ s.track.genre }}</span>
						<span v-if="s.reasons.length" class="pls-rec__why">{{
							reasonsText(s.reasons)
						}}</span>
					</span>
					<span class="pls-rec__col pls-rec__meta">{{
						formatBpm(s.track.bpm)
					}}</span>
					<span class="pls-rec__col pls-rec__meta">
						<span v-if="s.track._camelot">{{ keyLabel(s.track) }}</span>
						<span v-else>—</span>
					</span>
					<button class="pls-find__add" @click="addFound(s.track)">
						{{ t("library.playlists.add") }}
					</button>
				</li>
			</ul>
			<p v-else class="pls-find__none">
				{{ t("library.playlists.recNone") }}
			</p>
		</section>
	</div>
</template>

<style scoped>
/* staccata dalle schede (Tracks, Albums, ...) che stanno subito sopra */
.pls__bar {
	display: flex;
	flex-wrap: wrap;
	align-items: center;
	justify-content: space-between;
	gap: 1rem;
	margin-top: 1.5rem;
}
.pls__actions {
	display: flex;
	flex-wrap: wrap;
	align-items: center;
	gap: 0.75rem;
}
.pls__btn {
	display: inline-flex;
	align-items: center;
	gap: 0.375rem;
}
.pls__btn .material-icons {
	font-size: 18px;
}
.pls__btn--outline {
	border-color: var(--table-highlight);
}
.pls__btn--outline:hover:not([disabled]) {
	border-color: var(--foreground);
}
.pls__link {
	height: auto;
	padding: 0;
	color: var(--primary-ink);
	text-transform: none;
}
.pls__folder {
	display: flex;
	align-items: center;
	gap: 0.4rem;
	min-width: 0;
	max-width: 100%;
	margin: 0;
}
/* il cestino ha le stesse proporzioni dell'icona del menu ordina/esporta, non delle icone grandi */
.library__actions-icon.pls__delete .material-icons {
	font-size: 24px;
}
.pls__name-input {
	min-width: 16rem;
	min-height: 2.5rem;
	line-height: 2.5rem;
}
.pls__mosaic {
	position: relative;
	display: grid;
	aspect-ratio: 1 / 1;
	width: 100%;
	margin-bottom: 0.625rem;
	border-radius: 0.25rem;
	overflow: hidden;
	background: var(--secondary-background);
	cursor: pointer;
}
.pls__mosaic--4 {
	grid-template-columns: 1fr 1fr;
	grid-template-rows: 1fr 1fr;
}
.pls__mosaic img {
	width: 100%;
	height: 100%;
	object-fit: cover;
	transition: opacity 0.5s ease;
}
.pls__mosaic:hover img {
	opacity: 0.75;
}
.pls__mosaic-empty {
	display: flex;
	align-items: center;
	justify-content: center;
}
.pls__mosaic-empty .material-icons {
	font-size: 48px;
	opacity: 0.3;
}
.pls__mosaic--big {
	width: var(--hero-cover, 232px);
	height: var(--hero-cover, 232px);
	margin: 0;
	flex-shrink: 0;
	cursor: default;
	border-radius: 4px;
	box-shadow: 0 4px 60px rgba(0, 0, 0, 0.5);
}
.pls__play {
	position: absolute;
	top: 50%;
	left: 50%;
	display: flex;
	align-items: center;
	justify-content: center;
	width: 2.75rem;
	height: 2.75rem;
	padding: 0;
	border: 0;
	border-radius: 9999px;
	background: #000;
	color: #fff;
	opacity: 0;
	cursor: pointer;
	transform: translate(-50%, -50%);
	transition:
		opacity 0.5s ease,
		background-color 0.2s ease;
}
.pls__mosaic:hover .pls__play {
	opacity: 1;
}
.pls__play:hover {
	background: var(--primary-color);
	color: var(--primary-text);
}
.pls__cover-wrap {
	position: relative;
	flex-shrink: 0;
}
.pls__cover-pick {
	position: absolute;
	inset: 0;
	display: flex;
	flex-direction: column;
	align-items: center;
	justify-content: center;
	gap: 0.25rem;
	padding: 0;
	border: 0;
	border-radius: 4px;
	background: rgba(0, 0, 0, 0.7);
	color: #fff;
	font-size: 1rem;
	opacity: 0;
	cursor: pointer;
	transition: opacity 150ms ease;
}
.pls__cover-pick .material-icons {
	font-size: 48px;
}
.pls__cover-wrap:hover .pls__cover-pick,
.pls__cover-pick:focus-visible {
	opacity: 1;
}
.pls__cover-pick:disabled {
	cursor: wait;
}
.pls__cover-actions {
	position: absolute;
	top: 0.4rem;
	right: 0.4rem;
	display: flex;
	gap: 0.3rem;
	opacity: 0;
	transition: opacity 150ms ease;
}
.pls__cover-wrap:hover .pls__cover-actions {
	opacity: 1;
}
.pls__cover-btn {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 2rem;
	height: 2rem;
	padding: 0;
	border: 0;
	border-radius: 9999px;
	background: rgba(0, 0, 0, 0.6);
	color: #fff;
	cursor: pointer;
	transition: background-color 0.2s ease;
}
.pls__cover-btn:hover {
	background: var(--primary-color);
	color: var(--primary-text);
}
.pls__cover-btn .material-icons {
	font-size: 18px;
}
.pls__title {
	cursor: pointer;
}
.pls__edit {
	font-size: 0.35em;
	opacity: 0;
	vertical-align: middle;
	transition: opacity 0.2s ease;
}
.pls__title:hover .pls__edit {
	opacity: 0.6;
}
.pls__sort {
	width: auto;
	min-height: 2rem;
	height: 2rem;
	line-height: 2rem;
	padding-left: 0.75rem;
	font-size: 0.875rem;
	font-weight: 400;
	border-radius: 9999px !important;
	background-color: transparent !important;
	color: var(--muted-foreground);
}
.pls__sort:hover {
	color: var(--foreground);
}
.pls__handle {
	width: 2rem;
	cursor: grab;
	opacity: 0.4;
}
.pls__handle .material-icons {
	font-size: 20px;
	vertical-align: middle;
}
.library__row:hover .pls__handle {
	opacity: 0.8;
}
.pls__row--over td {
	box-shadow: inset 0 2px 0 var(--primary-color);
}

/* cerca e aggiungi */
.pls-find {
	margin-top: 2rem;
	padding-top: 1.5rem;
	border-top: 1px solid var(--border-subtle);
}
.pls-find__more {
	padding: 0;
	border: 0;
	background: none;
	color: var(--muted-foreground);
	font-size: 0.875rem;
	font-weight: 700;
	cursor: pointer;
}
.pls-find__more:hover {
	color: var(--foreground);
}
.pls-find__head {
	display: flex;
	align-items: center;
	justify-content: space-between;
}
.pls-find__title {
	margin: 0 0 1rem;
	font-size: 1.5rem;
	font-weight: 700;
}
.pls-find__close {
	display: flex;
	padding: 0;
	border: 0;
	background: none;
	color: var(--muted-foreground);
	cursor: pointer;
}
.pls-find__close:hover {
	color: var(--foreground);
}
.pls-find__search {
	display: flex;
	align-items: center;
	gap: 0.5rem;
	width: min(364px, 100%);
	height: 40px;
	padding: 0 0.75rem;
	border-radius: 4px;
	background: var(--secondary-background);
	color: var(--muted-foreground);
}
.pls-find__search:focus-within {
	box-shadow: inset 0 0 0 1px var(--foreground);
}
.pls-find__search input {
	flex: 1;
	min-width: 0;
	height: 100%;
	min-height: 0;
	padding: 0;
	border: 0;
	background: transparent;
	color: var(--foreground);
	font-size: 0.875rem;
	outline: none;
}
.pls-find__list {
	margin: 1rem 0 0;
	padding: 0;
	list-style: none;
}
.pls-find__row {
	display: grid;
	grid-template-columns: 40px minmax(0, 4fr) minmax(0, 3fr) auto;
	align-items: center;
	gap: 12px;
	height: 56px;
	padding: 0 16px;
	border-radius: 4px;
}
.pls-find__row:hover {
	background: var(--row-hover);
}
.pls-find__img {
	width: 40px;
	height: 40px;
	border-radius: 4px;
	object-fit: cover;
	background: var(--cover-placeholder);
}
.pls-find__text {
	display: flex;
	flex-direction: column;
	min-width: 0;
}
.pls-find__name,
.pls-find__sub,
.pls-find__album {
	overflow: hidden;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.pls-find__name {
	font-size: 1rem;
	color: var(--foreground);
}
.pls-find__sub,
.pls-find__album {
	font-size: 0.875rem;
	color: var(--muted-foreground);
}
.pls-find__add {
	height: 32px;
	padding: 0 1rem;
	border: 1px solid var(--border-strong);
	border-radius: 9999px;
	background: transparent;
	color: var(--foreground);
	font-size: 0.875rem;
	font-weight: 700;
	cursor: pointer;
}
.pls-find__add:hover {
	border-color: var(--foreground);
	transform: scale(1.04);
}
.pls-find__none {
	margin-top: 1rem;
	color: var(--muted-foreground);
	font-size: 0.875rem;
}

/* Consigliati, in fondo alle playlist */
.pls-rec {
	margin-top: 2.5rem;
}
.pls-rec__head {
	display: flex;
	align-items: flex-end;
	justify-content: space-between;
	gap: 1rem;
}
.pls-rec__title {
	margin: 0;
	font-size: 1.5rem;
	font-weight: 700;
}
.pls-rec__sub {
	margin: 0.25rem 0 0;
	color: var(--muted-foreground);
	font-size: 0.875rem;
}
.pls-rec__refresh {
	display: inline-flex;
	flex: none;
	align-items: center;
	gap: 0.25rem;
	padding: 0;
	border: 0;
	background: none;
	color: var(--muted-foreground);
	font-size: 0.875rem;
	font-weight: 700;
	cursor: pointer;
}
.pls-rec__refresh .material-icons {
	font-size: 20px;
}
.pls-rec__refresh:hover {
	color: var(--foreground);
}
.pls-rec__row {
	/* BPM e tonalità in due colonne a larghezza fissa, allineate riga per riga;
	   l'ultima colonna è larga quanto il pulsante Add anche nell'intestazione */
	display: grid;
	grid-template-columns: 40px minmax(0, 4fr) minmax(0, 3fr) 72px 72px 72px;
	align-items: center;
	gap: 12px;
}
.pls-rec__header {
	height: 36px;
	padding: 0 16px;
	border-bottom: 1px solid var(--border-subtle);
	margin-bottom: 8px;
	color: var(--muted-foreground);
	font-size: 0.75rem;
	font-weight: 700;
	letter-spacing: 0.08em;
	text-transform: uppercase;
}
.pls-rec__col {
	justify-content: center;
	text-align: center;
}
.pls-rec__row .pls-find__add {
	justify-self: end;
}
.pls-rec__cover {
	position: relative;
	display: block;
	width: 40px;
	height: 40px;
	padding: 0;
	border: 0;
	border-radius: 4px;
	background: none;
	cursor: pointer;
}
.pls-rec__cover .material-icons {
	position: absolute;
	inset: 0;
	display: flex;
	align-items: center;
	justify-content: center;
	border-radius: 4px;
	background: rgb(0 0 0 / 0.5);
	color: #fff;
	opacity: 0;
	transition: opacity 120ms ease;
}
.pls-rec__row:hover .pls-rec__cover .material-icons,
.pls-rec__row.library__row--current .pls-rec__cover .material-icons {
	opacity: 1;
}
.pls-rec__why {
	overflow: hidden;
	color: var(--primary-ink);
	font-size: 0.75rem;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.pls-rec__meta {
	display: flex;
	align-items: center;
	color: var(--muted-foreground);
	font-size: 0.875rem;
	white-space: nowrap;
}
</style>
