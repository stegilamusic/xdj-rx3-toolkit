<script lang="ts">
import { ref } from "vue";

// Stato a livello di modulo: il listener IPC dell'avanzamento va registrato una sola volta
const scanProgress = ref<{ done: number; total: number } | null>(null);
let progressListenerAttached = false;
</script>

<script setup lang="ts">
import { useHeroColor } from "@/utils/cover-color";
import BaseTab from "@/components/globals/BaseTab.vue";
import BaseTabs from "@/components/globals/BaseTabs.vue";
import LibraryTrackInfo from "@/components/library/LibraryTrackInfo.vue";
import LibraryPlaylists from "@/components/library/LibraryPlaylists.vue";
import TrackActions from "@/components/library/TrackActions.vue";
import { favorites, setFavoritesFrom } from "@/utils/library-favorites";
import { libraryNav } from "@/utils/library-nav";
import { onBack } from "@/utils/back-nav";
import { rememberPage } from "@/utils/home-history";
import {
	artistPhoto,
	pickArtistPhoto,
	removeArtistPhoto,
} from "@/utils/artist-photos";
import { openPlaylistMenu } from "@/utils/library-playlists";
import { emitter } from "@/utils/emitter";
import { isCurrent, isPlaying, play } from "@/utils/library-player";
import {
	albumKeyOf,
	camelotOrder,
	coverSrc,
	formatBpm,
	formatDuration,
	formatLongDuration,
	heroTitleSize,
	formatSize,
	isNew,
	keyLabel,
	keyStyle,
	MUSICAL_NAME,
	NO_ALBUM,
	onCoverError,
	plain,
	primaryArtist,
	readStorage,
	scoreColor,
	setLibraryStart,
	splitArtists,
	toCamelot,
	toRawTrack,
	trackNumber,
	writeStorage,
	type LibTrack,
} from "@/utils/library-common";
import {
	background,
	computeDuplicates,
	enqueueAnalysis,
	enqueueQuality,
	isLibraryUnreachableError,
	chooseLibraryFolder,
	libraryFolder as folderPath,
	libraryReach,
	libraryScan,
	loadLibraryFolder,
	type AnalysisEvent,
	type QualityEvent,
} from "@/utils/library-background";
import { stemRefreshTick } from "@/utils/stem-refresh";
import { toast } from "@/utils/toasts";
import {
	computed,
	nextTick,
	onBeforeUnmount,
	onMounted,
	reactive,
	shallowRef,
	triggerRef,
	watch,
} from "vue";
import { confirmDialog } from "@/utils/confirm";
import SortMenu from "@/components/library/SortMenu.vue";
import UnreachableNotice from "@/components/globals/UnreachableNotice.vue";
import { useI18n } from "vue-i18n";
import { pinia } from "@/stores";
import { useAppInfoStore } from "@/stores/appInfo";

const { t, locale } = useI18n();

const appInfoStore = useAppInfoStore(pinia);

type Track = LibTrack;

async function apiInvoke(channel: string, ...args: any[]) {
	if (typeof window === "undefined" || !window.api) {
		throw new Error(t("library.noElectron"));
	}
	return await window.api.invoke(channel, ...args);
}

const PAGE_SIZE = 120;
const VIEW_KEY = "rx3-library-view";
const IGNORED_DUPS_KEY = "rx3-library-ignored-dups";

const progress = scanProgress;
const tracks = shallowRef<Track[]>([]);
const scanning = ref(false);
const loaded = ref(false);
// sezioni (cosa si guarda) e vista (come lo si guarda: copertine o elenco)
type Section =
	| "tracks"
	| "favorites"
	| "albums"
	| "artists"
	| "playlists"
	| "duplicates";
const SECTION_KEY = "rx3-library-section";
const savedSection = readStorage(SECTION_KEY) as Section | null;
const section = ref<Section>(
	savedSection &&
		["tracks", "favorites", "albums", "artists", "playlists"].includes(
			savedSection
		)
		? savedSection
		: "tracks"
);
const view = ref<"grid" | "list">(
	readStorage(VIEW_KEY) === "list" ? "list" : "grid"
);
/** una pagina (album, artista, playlist) è aperta al posto dell'elenco */
const playlistOpen = ref(false);
const playlistsRef = ref<InstanceType<typeof LibraryPlaylists> | null>(null);

// dimensioni fisse: schede da 180px in griglia, righe da 56px in elenco
const zoomStyle = {
	"--lib-card": "180px",
	"--lib-row": "56px",
	"--lib-thumb": "40px",
};
const visibleCount = ref(PAGE_SIZE);
const sentinel = ref<HTMLElement | null>(null);
const infoTrack = shallowRef<Track | null>(null);

const filters = reactive({
	format: "",
	quality: "",
	key: "",
	duration: "",
	bpmMin: "" as string | number,
	bpmMax: "" as string | number,
});
const sortBy = ref("artist");
const sortDir = ref<"asc" | "desc">("asc");

/** Riproduce nel player in basso; la coda è l'elenco visibile (o l'album aperto). */
function playTrack(track: Track, queue?: Track[]) {
	play(track, queue ?? filtered.value);
}

const relTime = computed(
	() => new Intl.RelativeTimeFormat(locale.value, { numeric: "auto" })
);
/** "2 settimane fa", per la colonna "Aggiunto il giorno". */
function addedAgo(ts?: number): string {
	if (!ts) return "—";
	const sec = ts - Date.now() / 1000;
	const abs = Math.abs(sec);
	const steps: [number, Intl.RelativeTimeFormatUnit][] = [
		[60, "second"],
		[3600, "minute"],
		[86400, "hour"],
		[604800, "day"],
		[2629800, "week"],
		[31557600, "month"],
		[Infinity, "year"],
	];
	const div: Record<string, number> = {
		second: 1,
		minute: 60,
		hour: 3600,
		day: 86400,
		week: 604800,
		month: 2629800,
		year: 31557600,
	};
	const unit = steps.find(([lim]) => abs < lim)![1];
	return relTime.value.format(Math.round(sec / div[unit]), unit);
}
/** Dettagli tecnici del file, nel suggerimento della colonna Formato. */
function formatDetails(track: Track): string {
	return [
		track.codec,
		track.bitrate ? `${track.bitrate} kbps` : "",
		track.size ? formatSize(track.size) : "",
		track.quality_score != null
			? `${t("library.qualityScore")} ${track.quality_score}`
			: "",
	]
		.filter(Boolean)
		.join(" · ");
}

function openInfo(track: Track) {
	infoTrack.value = track;
}

function onQualitySaved(p: { path: string; score: number; verdict: string }) {
	const tr = tracks.value.find((x) => x.path === p.path);
	if (tr) {
		tr.quality_score = p.score;
		tr.quality_verdict = p.verdict;
		triggerRef(tracks);
		if (infoTrack.value?.path === p.path) triggerRef(infoTrack);
	}
}

// ---------- album ----------
// Ordinando per album la libreria mostra gli album; cliccandone uno si apre la sua pagina.

interface Album {
	key: string;
	name: string;
	artist: string;
	year?: number;
	cover?: Track;
	tracks: Track[];
	duration: number;
	formats: string[];
}

const openedAlbumKey = ref<string | null>(null);

function groupAlbums(list: Track[]): Album[] {
	const groups = new Map<string, Track[]>();
	for (const tr of list) {
		const key = albumKeyOf(tr);
		if (!groups.has(key)) groups.set(key, []);
		groups.get(key)!.push(tr);
	}
	const collator = new Intl.Collator(undefined, {
		sensitivity: "base",
		numeric: true,
	});
	return [...groups].map(([key, trs]) => {
		const sorted = [...trs].sort(
			(a, b) =>
				trackNumber(a) - trackNumber(b) ||
				collator.compare(a.title || "", b.title || "")
		);
		const artists = [
			...new Set(sorted.map((tr) => primaryArtist(tr.artist)).filter(Boolean)),
		];
		return {
			key,
			name: key === NO_ALBUM ? t("library.noAlbum") : sorted[0].album!.trim(),
			artist:
				artists.length === 1
					? artists[0]
					: artists.length
						? t("library.variousArtists")
						: "",
			year: Math.max(0, ...sorted.map((tr) => tr.year || 0)) || undefined,
			cover: sorted.find((tr) => tr.cover_id),
			tracks: sorted,
			duration: sorted.reduce((sum, tr) => sum + (tr.duration || 0), 0),
			formats: [
				...new Set(sorted.map((tr) => tr.codec).filter(Boolean)),
			] as string[],
		};
	});
}

// Dichiarato qui (prima di albumMode/albums/artistsList, che lo usano) per
// evitare un ReferenceError "Cannot access 'filtered' before initialization":
// prima stava molto più sotto nel file, dopo i computed che lo referenziano.
const filtered = computed(() => {
	const tokens = libraryNav.search.toLowerCase().split(/\s+/).filter(Boolean);
	const bpmMin = Number(filters.bpmMin) || 0;
	const bpmMax = Number(filters.bpmMax) || 0;
	const keyNum = filters.key ? filters.key : null;
	const keySet = keyNum ? new Set([`${keyNum}A`, `${keyNum}B`]) : null;

	const list = tracks.value.filter((tr) => {
		if (tokens.length && !tokens.every((tk) => tr._search.includes(tk)))
			return false;
		if (filters.format && tr.codec !== filters.format) return false;
		if (keySet && !keySet.has(tr._camelot)) return false;
		if (filters.quality) {
			const br = tr.bitrate || 0;
			if (filters.quality === "lossless" && !tr.lossless) return false;
			if (filters.quality === "320" && !(tr.lossless || br >= 315))
				return false;
			if (filters.quality === "256" && !(tr.lossless || br >= 250))
				return false;
			if (filters.quality === "low" && (tr.lossless || br >= 250)) return false;
		}
		if (filters.duration) {
			const d = tr.duration || 0;
			if (filters.duration === "short" && !(d && d < 180)) return false;
			if (filters.duration === "medium" && !(d >= 180 && d <= 300))
				return false;
			if (filters.duration === "long" && !(d > 300)) return false;
		}
		if (bpmMin && !(tr.bpm && tr.bpm >= bpmMin)) return false;
		if (bpmMax && !(tr.bpm && tr.bpm <= bpmMax)) return false;
		if (section.value === "favorites" && !favorites.has(tr.path)) return false;
		return true;
	});

	const dir = sortDir.value === "asc" ? 1 : -1;
	const key = sortBy.value;
	const collator = new Intl.Collator(undefined, {
		sensitivity: "base",
		numeric: true,
	});
	list.sort((a: any, b: any) => {
		const va = key === "musical_key" ? a._camelot : a[key];
		const vb = key === "musical_key" ? b._camelot : b[key];
		const emptyA = va == null || va === "";
		const emptyB = vb == null || vb === "";
		// i valori mancanti vanno sempre in fondo
		if (emptyA || emptyB) return emptyA && emptyB ? 0 : emptyA ? 1 : -1;
		let r: number;
		if (key === "musical_key") r = camelotOrder(va) - camelotOrder(vb);
		else if (typeof va === "number" && typeof vb === "number") r = va - vb;
		else r = collator.compare(String(va), String(vb));
		if (r === 0 && key !== "title")
			r = collator.compare(a.title || "", b.title || "");
		return r * dir;
	});
	return list;
});

const albumMode = computed(() => section.value === "albums");
const albumSortBy = ref<"name" | "artist" | "year" | "tracks" | "added">(
	"name"
);

const albums = computed(() => {
	if (!albumMode.value) return [];
	const collator = new Intl.Collator(undefined, {
		sensitivity: "base",
		numeric: true,
	});
	const dir = sortDir.value === "asc" ? 1 : -1;
	const key = albumSortBy.value;
	const added = (a: Album) =>
		Math.max(0, ...a.tracks.map((tr) => tr.added_at || 0));
	return groupAlbums(filtered.value).sort((a, b) => {
		if (a.key === NO_ALBUM) return 1;
		if (b.key === NO_ALBUM) return -1;
		let r = 0;
		if (key === "artist") r = collator.compare(a.artist, b.artist);
		else if (key === "year") r = (a.year || 0) - (b.year || 0);
		else if (key === "tracks") r = a.tracks.length - b.tracks.length;
		else if (key === "added") r = added(a) - added(b);
		return (r || collator.compare(a.name, b.name)) * dir;
	});
});

const visibleAlbums = computed(() => albums.value.slice(0, visibleCount.value));

/** La pagina dell'album mostra tutti i suoi brani, anche quelli esclusi dai filtri. */
const openedAlbum = computed(() =>
	openedAlbumKey.value
		? groupAlbums(tracks.value).find((a) => a.key === openedAlbumKey.value) ||
			null
		: null
);

function openAlbum(album: Album) {
	openedAlbumKey.value = album.key;
	document.getElementById("content")?.scrollTo(0, 0);
}

function closeAlbum() {
	openedAlbumKey.value = null;
}

function playAlbum(album: Album, from?: Track) {
	const first = from || album.tracks.find((tr) => tr.id);
	if (first) play(first, album.tracks);
}

function albumArtistClick(album: Album) {
	if (album.artist && album.artist !== t("library.variousArtists"))
		openArtist(album.artist);
}

// Dichiarato qui (anche se usato per i duplicati più avanti) perché
// sectionTabs lo referenzia subito sotto: evita un ReferenceError
// "Cannot access 'duplicates' before initialization" quando sectionTabs
// viene valutato prima che lo script arrivi alla sezione duplicati.
const duplicates = shallowRef<{ key: string; tracks: Track[] }[]>([]);

const sectionTabs = computed<{ id: Section; label: string }[]>(() => [
	{ id: "tracks", label: t("library.tracks") },
	{ id: "favorites", label: t("library.favoritesTab") },
	{ id: "albums", label: t("library.albumsTitle") },
	{ id: "artists", label: t("library.artistsTitle") },
	{ id: "playlists", label: t("library.playlists.tab") },
	{ id: "duplicates", label: t("library.duplicates") },
]);

function tracksLabel(n: number): string {
	return n === 1
		? t("library.oneTrack")
		: t("library.tracksCount", { count: n });
}

// ---------- artista ----------
// Pagina con tutti i brani in cui compare l'artista (anche featuring e collaborazioni).

const openedArtist = ref<string | null>(null);
// colore dell'header ricavato dalla copertina / foto
const albumHero = useHeroColor(
	() => (openedAlbum.value?.cover ? coverSrc(openedAlbum.value.cover) : null),
	() => openedAlbum.value?.name
);
const artistHero = useHeroColor(
	() =>
		openedArtist.value
			? artistPicture(openedArtist.value, artistTracks.value)
			: null,
	() => openedArtist.value
);
const artistTracks = computed(() => {
	const name = openedArtist.value?.toLowerCase();
	if (!name) return [];
	return tracks.value.filter((tr) =>
		splitArtists(tr.artist).some((a) => a.toLowerCase() === name)
	);
});
const artistAlbums = computed(() =>
	groupAlbums(artistTracks.value).filter((a) => a.key !== NO_ALBUM)
);

function openArtist(name?: string) {
	if (!name) return;
	openedAlbumKey.value = null;
	openedArtist.value = name;
	document.getElementById("content")?.scrollTo(0, 0);
}

function closeArtist() {
	openedArtist.value = null;
}
/** la foto scelta dall'utente, altrimenti la copertina di un suo brano */
function artistPicture(name: string, list: Track[]): string | null {
	const track = list.find((tr) => tr.cover_id && coverSrc(tr));
	return artistPhoto(name) || (track ? coverSrc(track) : null);
}
async function changePhoto(name: string) {
	if (name && (await pickArtistPhoto(name)))
		toast(t("artistPhoto.changed", { name }), "done");
}
function resetPhoto(name: string) {
	removeArtistPhoto(name);
	toast(t("artistPhoto.removed", { name }), "done");
}

// ---------- sezione Artisti ----------

interface ArtistEntry {
	name: string;
	tracks: Track[];
	albums: number;
	duration: number;
}
const artistSortBy = ref<"name" | "tracks" | "albums">("name");

const artistsList = computed<ArtistEntry[]>(() => {
	if (section.value !== "artists") return [];
	const map = new Map<
		string,
		{ name: string; tracks: Track[]; albums: Set<string> }
	>();
	for (const tr of filtered.value) {
		for (const name of splitArtists(tr.artist)) {
			const k = name.toLowerCase();
			let e = map.get(k);
			if (!e) map.set(k, (e = { name, tracks: [], albums: new Set() }));
			e.tracks.push(tr);
			const ak = albumKeyOf(tr);
			if (ak !== NO_ALBUM) e.albums.add(ak);
		}
	}
	const collator = new Intl.Collator(undefined, {
		sensitivity: "base",
		numeric: true,
	});
	const dir = sortDir.value === "asc" ? 1 : -1;
	const key = artistSortBy.value;
	return [...map.values()]
		.map((e) => ({
			name: e.name,
			tracks: e.tracks,
			albums: e.albums.size,
			duration: e.tracks.reduce((s, tr) => s + (tr.duration || 0), 0),
		}))
		.sort((a, b) => {
			let r = 0;
			if (key === "tracks") r = a.tracks.length - b.tracks.length;
			else if (key === "albums") r = a.albums - b.albums;
			return (r || collator.compare(a.name, b.name)) * dir;
		});
});
const visibleArtists = computed(() =>
	artistsList.value.slice(0, visibleCount.value)
);

function artistMeta(a: ArtistEntry) {
	return (
		tracksLabel(a.tracks.length) +
		(a.albums === 1
			? " · " + t("library.oneAlbum")
			: a.albums
				? " · " + t("library.albumsCount", { count: a.albums })
				: "")
	);
}

const pageOpen = computed(
	() => !!(openedAlbum.value || openedArtist.value || playlistOpen.value)
);

// navigazione richiesta dal player (titolo -> album, artista -> pagina artista)
async function applyNav() {
	if (libraryNav.section) {
		openedAlbumKey.value = null;
		openedArtist.value = null;
		const sec = libraryNav.section as Section;
		const id = libraryNav.playlistId;
		libraryNav.section = null;
		libraryNav.playlistId = null;
		if (section.value === "playlists" && sec === "playlists")
			playlistsRef.value?.close();
		section.value = sec;
		if (id != null) {
			await nextTick();
			playlistsRef.value?.openById(id);
		}
		return;
	}
	if (libraryNav.albumKey) {
		openedArtist.value = null;
		openedAlbumKey.value = libraryNav.albumKey;
		document.getElementById("content")?.scrollTo(0, 0);
	} else if (libraryNav.artist) {
		openArtist(libraryNav.artist);
	}
	if (libraryNav.infoPath) {
		const tr = tracks.value.find((x) => x.path === libraryNav.infoPath);
		if (tr) openInfo(tr);
	}
	libraryNav.albumKey = null;
	libraryNav.artist = null;
	libraryNav.infoPath = null;
}
watch(() => libraryNav.seq, applyNav);
// scrivendo nella ricerca si torna all'elenco: i risultati sono lì
watch(
	() => libraryNav.search,
	(search) => {
		if (!search) return;
		openedAlbumKey.value = null;
		openedArtist.value = null;
		if (section.value === "playlists" || section.value === "duplicates")
			section.value = "tracks";
	}
);

function addToPlaylist(e: MouseEvent, list: Track[]) {
	openPlaylistMenu(
		e,
		list.map((tr) => tr.path)
	);
}

// ---------- caricamento / scansione ----------

function prepare(raw: any[]): Track[] {
	return raw.map((tr) => ({
		...tr,
		_search: [tr.title, tr.artist, tr.album, tr.filename]
			.filter(Boolean)
			.join(" ")
			.toLowerCase(),
		_camelot: toCamelot(tr.musical_key),
	}));
}

async function loadTracks() {
	try {
		const result: any[] = await apiInvoke(
			"library:getTracks",
			folderPath.value
		);
		tracks.value = prepare(result || []);
		setLibraryStart(tracks.value);
		setFavoritesFrom(tracks.value);
	} catch (e: any) {
		toast(e.message || t("library.loadError"), "error");
	} finally {
		loaded.value = true;
	}
}

async function scanLibrary(force = false) {
	if (scanning.value) return;
	if (!folderPath.value) {
		toast(t("library.noFolder"), "warning");
		return;
	}
	scanning.value = true;
	progress.value = { done: 0, total: 0 };
	toast(t("library.scanning"), "loading", false, "library-scan");
	try {
		await apiInvoke("library:scan", folderPath.value, force);
		await loadTracks();
		toast(
			t("library.scanDone", { count: tracks.value.length }),
			"done",
			true,
			"library-scan"
		);
	} catch (e: any) {
		if (isLibraryUnreachableError(e))
			toast(t("library.unreachable.toast"), "cloud_off", true, "library-scan");
		else
			toast(e.message || t("library.scanError"), "error", true, "library-scan");
	} finally {
		scanning.value = false;
		progress.value = null;
	}
	// BPM e tonalità mancanti: analisi silenziosa in background
	enqueueAnalysis(tracks.value);
	enqueueQuality(tracks.value);
	computeDuplicates(tracks.value);
}

// Aggiornamento automatico: l'app osserva la cartella e la riscansiona da sola
// (vedi watchLibraryFolder); qui si ricaricano solo i brani.
function onLibraryChanged() {
	loadTracks();
	refreshStemPresence();
}

let refreshTimer: ReturnType<typeof setTimeout> | null = null;
function onAnalysis(ev: AnalysisEvent) {
	const tr = tracks.value.find((x) => x.path === ev.path);
	if (!tr) return;
	if (!tr.bpm && ev.bpm) {
		tr.bpm = ev.bpm;
		tr.bpm_source = "analysis";
	}
	// la tonalità analizzata si aggiorna, quella scritta nel tag resta
	if (tr.key_source !== "tag" && ev.key) {
		tr.musical_key = ev.key;
		tr.key_source = "analysis";
		tr._camelot = toCamelot(ev.key);
	}
	if (refreshTimer) return;
	refreshTimer = setTimeout(() => {
		refreshTimer = null;
		triggerRef(tracks);
		if (infoTrack.value) triggerRef(infoTrack);
	}, 500);
}

function onQuality(ev: QualityEvent) {
	const tr = tracks.value.find((x) => x.path === ev.path);
	if (!tr) return;
	tr.quality_score = ev.score;
	tr.quality_verdict = ev.verdict;
	if (refreshTimer) return;
	refreshTimer = setTimeout(() => {
		refreshTimer = null;
		triggerRef(tracks);
	}, 500);
}

// ---------- duplicati ----------

const dupSelected = reactive(new Set<string>());
const movingDuplicates = ref(false);
const ignoredDups = new Set<string>(
	JSON.parse(readStorage(IGNORED_DUPS_KEY) || "[]")
);

/** Un gruppo ignorato resta ignorato finché contiene esattamente gli stessi file. */
function groupId(group: { tracks: Track[] }) {
	return group.tracks
		.map((tr) => tr.path)
		.sort()
		.join("|");
}

/** Applica i gruppi di duplicati (calcolati qui o dal servizio in background). */
function applyDuplicates(result: any[] | null) {
	const byPath = new Map(tracks.value.map((tr) => [tr.path, tr]));
	duplicates.value = (result || [])
		.map((g) => ({
			key: g.key,
			tracks: g.tracks.map(
				(tr: any) => byPath.get(tr.path) || prepare([tr])[0]
			),
		}))
		.filter((g) => !ignoredDups.has(groupId(g)));
	const present = new Set(
		duplicates.value.flatMap((g) => g.tracks.map((tr) => tr.path))
	);
	[...dupSelected].forEach((p) => !present.has(p) && dupSelected.delete(p));
}

async function findDuplicates(switchTab = true) {
	try {
		const result: any[] = await apiInvoke(
			"library:duplicates",
			plain(tracks.value.map(toRawTrack))
		);
		applyDuplicates(result);
		if (switchTab) {
			if (duplicates.value.length) {
				section.value = "duplicates";
				toast(
					t("library.dupGroups", { count: duplicates.value.length }),
					"content_copy"
				);
			} else {
				toast(t("library.noDuplicates"), "done");
			}
		}
	} catch (e: any) {
		toast(e.message || t("library.dupError"), "error");
	}
}

function onDuplicates(result: any[]) {
	applyDuplicates(result);
}

function toggleDup(track: Track) {
	if (dupSelected.has(track.path)) dupSelected.delete(track.path);
	else dupSelected.add(track.path);
}

function selectSuggested() {
	dupSelected.clear();
	duplicates.value.forEach((g) =>
		g.tracks.slice(1).forEach((tr) => dupSelected.add(tr.path))
	);
}

function ignoreGroup(group: { key: string; tracks: Track[] }) {
	ignoredDups.add(groupId(group));
	writeStorage(IGNORED_DUPS_KEY, JSON.stringify([...ignoredDups]));
	group.tracks.forEach((tr) => dupSelected.delete(tr.path));
	duplicates.value = duplicates.value.filter((g) => g !== group);
}

/** Gruppi in cui sono selezionate tutte le copie (nessuna resterebbe in libreria). */
const groupsAllSelected = computed(
	() =>
		duplicates.value.filter((g) =>
			g.tracks.every((tr) => dupSelected.has(tr.path))
		).length
);

async function moveDuplicates() {
	const toMove = duplicates.value
		.flatMap((g) => g.tracks)
		.filter((tr) => dupSelected.has(tr.path));
	if (!toMove.length || movingDuplicates.value) return;
	let msg = t("library.moveConfirm", { count: toMove.length });
	if (groupsAllSelected.value)
		msg +=
			"\n\n" + t("library.moveAllWarning", { count: groupsAllSelected.value });
	if (!(await confirmDialog(msg))) return;

	movingDuplicates.value = true;
	const { moved: ok, failed: fail } = await apiInvoke(
		"library:moveDuplicates",
		folderPath.value,
		toMove.map((tr) => tr.path)
	);
	movingDuplicates.value = false;
	dupSelected.clear();
	toast(t("library.moveDone", { ok, fail }), fail ? "warning" : "done");
	await scanLibrary();
	await findDuplicates(false);
}

// ---------- filtri e ordinamento ----------

const keyGroups = computed(() => {
	const camelotKeys = [
		...new Set(tracks.value.map((tr) => tr._camelot).filter(Boolean)),
	];
	const groups: Record<string, { major: string; minor: string }> = {};
	for (const k of camelotKeys) {
		const m = k.match(/^(\d{1,2})([AB])$/);
		if (!m) continue;
		const num = m[1];
		const letter = m[2];
		const name = MUSICAL_NAME[k];
		if (!groups[num]) groups[num] = { major: "", minor: "" };
		if (letter === "B") groups[num].major = name;
		else groups[num].minor = name;
	}
	return Object.entries(groups)
		.map(([num, { major, minor }]) => ({
			camelot: num,
			label: minor ? `${major} / ${minor}` : major,
			sort: camelotOrder(`${num}B`),
		}))
		.sort((a, b) => a.sort - b.sort);
});

const activeKeyLabel = computed(
	() =>
		keyGroups.value.find((g) => g.camelot === filters.key)?.label || filters.key
);

const filtersActive = computed(
	() =>
		!!(
			libraryNav.search ||
			filters.format ||
			filters.quality ||
			filters.key ||
			filters.duration ||
			filters.bpmMin ||
			filters.bpmMax
		)
);

function resetFilters() {
	libraryNav.search = "";
	Object.assign(filters, {
		format: "",
		quality: "",
		key: "",
		duration: "",
		bpmMin: "",
		bpmMax: "",
	});
}

function filterByKey(track: Track) {
	if (track._camelot) filters.key = track._camelot.slice(0, -1);
}

const visible = computed(() => filtered.value.slice(0, visibleCount.value));

// Pallini colorati per gli stems disponibili (vocal/inst/drums), separati
// con LALAL.AI, nei colori degli stems.
const stemPresence = reactive<Record<number, Record<string, boolean>>>({});

async function refreshStemPresence() {
	const ids = visible.value
		.map((tr) => tr.id)
		.filter((id): id is number => !!id);
	if (!ids.length || !window.api?.invoke) return;
	const result = await window.api.invoke("stems:getPresence", ids);
	if (result) Object.assign(stemPresence, result);
}

watch(visible, refreshStemPresence, { immediate: true });
watch(stemRefreshTick, refreshStemPresence);

const STEM_ROLES = ["vocals", "instrumental", "drums"];
/** targhette brevi degli stems, come nella pagina Stems */
const STEM_TAG: Record<string, string> = {
	vocals: "VOCAL",
	instrumental: "INST",
	drums: "DRUMS",
};

/** tutti e tre gli stems, come nella pagina Stems: colorati se ci sono, grigi se mancano */
function stemDots(track: LibTrack) {
	const presence = (track.id && stemPresence[track.id]) || {};
	return STEM_ROLES.map((role) => ({
		role,
		ready: !!presence[role],
		color: `var(--stem-${role})`,
	}));
}
function stemTitle(dot: { role: string; ready: boolean }) {
	const name = t(`stemsPage.roles.${dot.role}`);
	return dot.ready ? name : `${t("stemsPage.separate")}: ${name}`;
}
const totalSize = computed(() =>
	tracks.value.reduce((sum, tr) => sum + (tr.size || 0), 0)
);

watch(
	() => [
		libraryNav.search,
		filters.format,
		filters.quality,
		filters.key,
		filters.duration,
		filters.bpmMin,
		filters.bpmMax,
		sortBy.value,
		sortDir.value,
	],
	() => {
		visibleCount.value = PAGE_SIZE;
	}
);
watch(section, (v) => {
	if (v !== "duplicates") writeStorage(SECTION_KEY, v);
	if (v !== "playlists") playlistOpen.value = false;
	visibleCount.value = PAGE_SIZE;
});
watch(view, (v) => writeStorage(VIEW_KEY, v));
watch([albumSortBy, artistSortBy], () => {
	visibleCount.value = PAGE_SIZE;
});

function setSort(key: string) {
	if (sortBy.value === key) {
		sortDir.value = sortDir.value === "asc" ? "desc" : "asc";
	} else {
		sortBy.value = key;
		sortDir.value = [
			"bitrate",
			"size",
			"added_at",
			"year",
			"quality_score",
		].includes(key)
			? "desc"
			: "asc";
	}
}

function sortClass(key: string) {
	return sortBy.value === key
		? sortDir.value === "asc"
			? "sort-asc"
			: "sort-desc"
		: "";
}

/* ---------- ordinamento (menu) ---------- */
const sortOptions = computed(() => {
	if (albumMode.value)
		return [
			{ value: "name", label: t("library.sortAlbum") },
			{ value: "artist", label: t("library.sortArtist") },
			{ value: "year", label: t("library.year") },
			{ value: "tracks", label: t("library.tracks") },
			{ value: "added", label: t("library.sortAdded") },
		];
	if (section.value === "artists")
		return [
			{ value: "name", label: t("library.sortName") },
			{ value: "tracks", label: t("library.tracks") },
			{ value: "albums", label: t("library.albumsTitle") },
		];
	return [
		{ value: "title", label: t("library.sortTitle") },
		{ value: "artist", label: t("library.sortArtist") },
		{ value: "album", label: t("library.sortAlbum") },
		{ value: "added_at", label: t("library.sortAdded") },
		{ value: "bpm", label: t("library.bpm") },
		{ value: "musical_key", label: t("library.key") },
		{ value: "duration", label: t("library.duration") },
		{ value: "year", label: t("library.year") },
		{ value: "quality_score", label: t("library.qualityScore") },
		{ value: "size", label: t("library.size") },
	];
});
const activeSortKey = computed(() =>
	albumMode.value
		? albumSortBy.value
		: section.value === "artists"
			? artistSortBy.value
			: sortBy.value
);
function setActiveSortKey(v: string) {
	if (albumMode.value) albumSortBy.value = v as typeof albumSortBy.value;
	else if (section.value === "artists")
		artistSortBy.value = v as typeof artistSortBy.value;
	else sortBy.value = v;
}

/* ---------- indice alfabetico (solo griglia, ordinamento per nome) ---------- */
const AZ_LETTERS = ["#", ..."ABCDEFGHIJKLMNOPQRSTUVWXYZ"];
const resultsBox = ref<HTMLElement | null>(null);
function azLetter(text: string | null | undefined) {
	const c = (text || "")
		.trim()
		.normalize("NFD")
		.replace(/[\u0300-\u036f]/g, "")
		.charAt(0)
		.toUpperCase();
	return c >= "A" && c <= "Z" ? c : "#";
}
/** testo su cui si basa l'indice, a seconda di vista e ordinamento; null = indice nascosto */
const azTexts = computed<string[] | null>(() => {
	if (view.value !== "grid") return null;
	if (albumMode.value) {
		if (albumSortBy.value === "name") return albums.value.map((a) => a.name);
		if (albumSortBy.value === "artist")
			return albums.value.map((a) => a.artist);
		return null;
	}
	if (section.value === "artists")
		return artistSortBy.value === "name"
			? artistsList.value.map((a) => a.name)
			: null;
	const k = sortBy.value;
	if (k !== "title" && k !== "artist" && k !== "album") return null;
	return filtered.value.map((tr: any) => tr[k] || "");
});
/** prima posizione di ogni lettera nell'elenco */
const azFirst = computed(() => {
	const m = new Map<string, number>();
	(azTexts.value || []).forEach((txt, i) => {
		const l = azLetter(txt);
		if (!m.has(l)) m.set(l, i);
	});
	return m;
});
const showAz = computed(
	() =>
		!pageOpen.value &&
		section.value !== "playlists" &&
		section.value !== "duplicates" &&
		!!azTexts.value &&
		azTexts.value.length > 12
);

/*
 * Scorrimento: schede e barra (conteggio, ordinamento, vista) restano
 * fisse in alto; l'indice alfabetico è una colonna accanto ai risultati che scorre con
 * la pagina e si ferma sotto la barra (position: sticky, nessun calcolo durante lo
 * scorrimento). Mentre scorri si accende la lettera della zona che stai guardando.
 */
const libraryRoot = ref<HTMLElement | null>(null);
const tabsEl = ref<{ $el?: HTMLElement } | null>(null);
const barStuck = ref(false);
const activeLetter = ref<string | null>(null);
function scrollParent(el: HTMLElement | null) {
	let p = el?.parentElement || null;
	while (p && !/(auto|scroll)/.test(getComputedStyle(p).overflowY))
		p = p.parentElement;
	return p;
}
let libScroller: HTMLElement | null = null;
let barObserver: ResizeObserver | null = null;
let scrollFrame = 0;
let tabsH = 0;
let barH = 0;
/** altezza di schede e barra: la colonna delle lettere si ferma subito sotto */
function measureBar() {
	const root = libraryRoot.value;
	if (!root) return;
	const tabs = tabsEl.value?.$el;
	const bar = root.querySelector<HTMLElement>(".library__toolbar");
	tabsH = tabs?.offsetHeight || 0;
	barH = tabsH + (bar?.offsetHeight || 0);
	root.style.setProperty("--lib-tabs-h", `${tabsH}px`);
	root.style.setProperty("--lib-bar-h", `${barH}px`);
	updateScrollState();
}
function updateScrollState() {
	const root = libraryRoot.value;
	if (!root || !libScroller) return;
	const viewTop = libScroller.getBoundingClientRect().top;
	const bar = root.querySelector<HTMLElement>(".library__toolbar");
	barStuck.value =
		!!bar && bar.getBoundingClientRect().top <= viewTop + tabsH + 0.5;
	// lettera attiva: quella del primo elemento visibile sotto la barra
	const grid = resultsBox.value?.querySelector(".release-grid");
	const texts = azTexts.value;
	if (!showAz.value || !grid || !texts) {
		activeLetter.value = null;
		return;
	}
	const items = grid.children;
	const limit = viewTop + barH + 8;
	let lo = 0;
	let hi = items.length - 1;
	let first = -1;
	while (lo <= hi) {
		const mid = (lo + hi) >> 1;
		if (items[mid].getBoundingClientRect().bottom > limit) {
			first = mid;
			hi = mid - 1;
		} else lo = mid + 1;
	}
	if (first < 0) {
		activeLetter.value = null;
		return;
	}
	// in una riga della griglia possono esserci due lettere: conta l'ultima, così
	// dopo un salto alla M (riga che inizia con le ultime L) resta accesa la M
	const rowTop = (items[first] as HTMLElement).offsetTop;
	let last = first;
	while (
		last + 1 < items.length &&
		(items[last + 1] as HTMLElement).offsetTop === rowTop
	)
		last++;
	activeLetter.value = azLetter(texts[last]);
}
function onLibScroll() {
	cancelAnimationFrame(scrollFrame);
	scrollFrame = requestAnimationFrame(updateScrollState);
}
watch(showAz, () => nextTick(measureBar));
onMounted(() => {
	libScroller = scrollParent(libraryRoot.value);
	libScroller?.addEventListener("scroll", onLibScroll, { passive: true });
	barObserver = new ResizeObserver(() => measureBar());
	if (libraryRoot.value) barObserver.observe(libraryRoot.value);
	nextTick(measureBar);
});
// "Recenti" nella Home: album e artisti della Libreria aperti di recente
watch(
	() => openedAlbum.value?.key,
	() => {
		const al = openedAlbum.value;
		if (!al || al.key === NO_ALBUM) return;
		rememberPage({
			kind: "album",
			id: al.key,
			title: al.name,
			sub: al.artist,
			image: al.cover?.cover_id
				? `rx3-cover://covers/${al.cover.cover_id}`
				: null,
			album: al.cover?.album || al.tracks[0]?.album,
			folder: al.cover?.folder || al.tracks[0]?.folder,
		});
	}
);
watch(openedArtist, (name) => {
	if (name)
		rememberPage({
			kind: "artist",
			id: name,
			title: name,
			image: artistPicture(name, artistTracks.value),
		});
});

// freccia indietro in alto a sinistra: prima chiude la pagina aperta nella Libreria
// (album, poi artista, poi playlist), solo dopo torna alla pagina precedente
const offBack = onBack(() => {
	if (openedAlbum.value) closeAlbum();
	else if (openedArtist.value) closeArtist();
	else if (playlistOpen.value) playlistsRef.value?.close();
	else return false;
	return true;
});
onBeforeUnmount(() => {
	offBack();
	barObserver?.disconnect();
	libScroller?.removeEventListener("scroll", onLibScroll);
	cancelAnimationFrame(scrollFrame);
});
async function jumpToLetter(l: string) {
	const idx = azFirst.value.get(l);
	if (idx == null) return;
	if (visibleCount.value <= idx)
		visibleCount.value = Math.ceil((idx + 1) / PAGE_SIZE) * PAGE_SIZE;
	await nextTick();
	const grid = resultsBox.value?.querySelector(".release-grid");
	const el = grid?.children[idx] as HTMLElement | undefined;
	// si ferma sotto la barra fissa (scroll-margin-top nel CSS)
	el?.scrollIntoView({ block: "start", behavior: "smooth" });
	activeLetter.value = l;
}

// Caricamento progressivo: altre PAGE_SIZE righe quando il fondo della lista entra in vista
let observer: IntersectionObserver | null = null;
const totalItems = computed(() =>
	albumMode.value
		? albums.value.length
		: section.value === "artists"
			? artistsList.value.length
			: filtered.value.length
);
const remainingItems = computed(() =>
	Math.max(0, totalItems.value - visibleCount.value)
);
function showMore() {
	if (visibleCount.value < totalItems.value) visibleCount.value += PAGE_SIZE;
}
watch(sentinel, (el, old) => {
	if (old && observer) observer.unobserve(old);
	if (el && observer) observer.observe(el);
});

onMounted(async () => {
	// la Libreria è una tabella con molte colonne: usa quasi tutta la larghezza disponibile
	document.getElementById("container")?.classList.add("container--wide");
	observer = new IntersectionObserver(
		(entries) => {
			if (entries.some((e) => e.isIntersecting)) showMore();
		},
		{ rootMargin: "600px" }
	);
	if (sentinel.value) observer.observe(sentinel.value);
	emitter.on("library:analysis", onAnalysis as any);
	emitter.on("library:quality", onQuality as any);
	emitter.on("library:duplicates", onDuplicates as any);
	emitter.on("library:changed", onLibraryChanged);

	if (!progressListenerAttached && window.api?.receive) {
		progressListenerAttached = true;
		window.api.receive(
			"library:scanProgress",
			(p: { done: number; total: number }) => {
				scanProgress.value = p;
			}
		);
	}

	await loadLibraryFolder().catch(() => "");
	if (folderPath.value) await loadTracks();
	else loaded.value = true;
	// duplicati già trovati dal servizio in background all'avvio
	if (background.duplicates) applyDuplicates(background.duplicates);
	else if (tracks.value.length) computeDuplicates(tracks.value);
	applyNav();
});

onBeforeUnmount(() => {
	document.getElementById("container")?.classList.remove("container--wide");
	observer?.disconnect();
	observer = null;
	emitter.off("library:analysis", onAnalysis as any);
	emitter.off("library:quality", onQuality as any);
	emitter.off("library:duplicates", onDuplicates as any);
	emitter.off("library:changed", onLibraryChanged);
});
</script>

<template>
	<div
		ref="libraryRoot"
		class="library"
		:class="{ 'library--az': showAz }"
		:style="zoomStyle"
	>
		<!-- Intestazione -->
		<h1 v-if="!pageOpen" class="page-title page-title--tight">
			{{ t("library.title") }}
		</h1>

		<p
			v-if="!pageOpen"
			class="secondary-text mb-6 flex flex-wrap items-center gap-x-2"
		>
			<span class="font-bold">{{ tracksLabel(tracks.length) }}</span>
			<span>·</span>
			<span>{{ formatSize(totalSize) }}</span>
			<template v-if="folderPath">
				<span>·</span>
				<i class="material-icons" style="font-size: 16px">folder</i>
				<span class="library__path" :title="folderPath">{{ folderPath }}</span>
			</template>
		</p>

		<!-- Cartella della libreria non raggiungibile (es. disco di rete spento) -->
		<UnreachableNotice
			v-if="!pageOpen && libraryReach.unreachable"
			:title="t('library.unreachable.title')"
			:text="t('library.unreachable.desc', { folder: libraryReach.folder })"
		/>

		<!-- Avanzamento scansione -->
		<div v-if="scanning && progress && progress.total" class="mt-4">
			<div class="library__progress">
				<div
					class="library__progress-bar"
					:style="{ width: (progress.done / progress.total) * 100 + '%' }"
				></div>
			</div>
			<p class="secondary-text mt-1">
				{{
					t("library.scanProgress", {
						done: progress.done,
						total: progress.total,
					})
				}}
			</p>
		</div>

		<!-- Libreria vuota -->
		<div
			v-if="loaded && !tracks.length && !scanning && !libraryScan.running"
			class="mt-16 flex flex-col items-center text-center"
		>
			<i class="material-icons mb-4" style="font-size: 72px; opacity: 0.35"
				>library_music</i
			>
			<h2 class="mb-2 text-2xl font-bold">
				{{ folderPath ? t("library.noTracks") : t("home.welcome.title") }}
			</h2>
			<p class="secondary-text mb-6 max-w-md">
				{{ folderPath ? t("library.noTracksDesc") : t("home.welcome.text") }}
			</p>
			<button
				v-if="folderPath"
				class="btn btn-primary library__btn"
				@click="scanLibrary()"
			>
				<i class="material-icons">search</i>
				{{ t("library.scanNow") }}
			</button>
			<button
				v-else
				class="btn btn-primary library__btn"
				@click="chooseLibraryFolder"
			>
				<i class="material-icons">folder</i>
				{{ t("library.chooseFolder") }}
			</button>
		</div>

		<!-- Pagina di un album -->
		<div
			v-else-if="openedAlbum"
			class="library__album-page"
			:style="{ '--hero': albumHero }"
		>
			<div class="library__album-head">
				<div class="library__album-cover">
					<img
						v-if="openedAlbum.cover && coverSrc(openedAlbum.cover)"
						:src="coverSrc(openedAlbum.cover)!"
						alt=""
						@error="onCoverError(openedAlbum.cover)"
					/>
					<div v-else class="library__cover-placeholder">
						<i class="material-icons">album</i>
					</div>
				</div>
				<div class="min-w-0">
					<p class="library__album-label">{{ t("library.album") }}</p>
					<h2
						class="library__album-title"
						:style="{ fontSize: heroTitleSize(openedAlbum.name) }"
					>
						{{ openedAlbum.name }}
					</h2>
					<p class="library__album-meta library__album-meta--artist">
						<span
							class="cursor-pointer hover:underline"
							@click="albumArtistClick(openedAlbum)"
							>{{ openedAlbum.artist || t("library.unknownArtist") }}</span
						>
					</p>
					<p class="library__album-meta">
						<template v-if="openedAlbum.year"
							>{{ openedAlbum.year }} ·
						</template>
						{{ tracksLabel(openedAlbum.tracks.length) }}
						· {{ formatLongDuration(openedAlbum.duration) }}
						<template v-if="openedAlbum.formats.length">
							· {{ openedAlbum.formats.join(" / ") }}</template
						>
					</p>
				</div>
			</div>

			<div class="library__actions">
				<button
					class="play-fab library__actions-play"
					:title="t('library.playAlbum')"
					:aria-label="t('library.playAlbum')"
					@click="playAlbum(openedAlbum)"
				>
					<i class="material-icons">play_arrow</i>
				</button>
				<button
					class="library__actions-icon"
					:title="t('library.playlists.add')"
					:aria-label="t('library.playlists.add')"
					@click="addToPlaylist($event, openedAlbum.tracks)"
				>
					<i class="material-icons">add_circle_outline</i>
				</button>
			</div>

			<table class="table--tracklist library__album-tracks table">
				<thead>
					<tr>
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
						v-for="(track, i) in openedAlbum.tracks"
						:key="track.path"
						class="library__row library__row--clickable"
						:class="{ 'library__row--current': isCurrent(track) }"
						:title="track.path"
						@click="playAlbum(openedAlbum, track)"
						@dblclick.stop="openInfo(track)"
					>
						<td class="library__num">
							<span class="library__num-text">{{
								trackNumber(track) < 9999 ? trackNumber(track) : i + 1
							}}</span>
							<span
								v-if="isPlaying(track)"
								class="library__eq"
								aria-hidden="true"
								><i /><i /><i /><i
							/></span>
							<i class="material-icons library__num-play">{{
								isPlaying(track) ? "pause" : "play_arrow"
							}}</i>
						</td>
						<td class="library__cell">
							<b>{{ track.title || track.filename }}</b>
							<div
								v-if="
									openedAlbum.artist === t('library.variousArtists') ||
									primaryArtist(track.artist) !== openedAlbum.artist
								"
								class="text-xs opacity-70"
							>
								{{ track.artist }}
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
							<div class="library__row-actions">
								<TrackActions :track="track" :queue="openedAlbum.tracks" />
							</div>
						</td>
					</tr>
				</tbody>
			</table>
		</div>

		<!-- Pagina di un artista: tutti i brani in cui compare (anche featuring) -->
		<div
			v-else-if="openedArtist"
			class="library__album-page"
			:class="{
				'library__album-page--banner': artistPhoto(openedArtist),
			}"
			:style="{
				'--hero': artistHero,
				'--hero-img': artistPhoto(openedArtist)
					? `url(${JSON.stringify(artistPhoto(openedArtist))})`
					: undefined,
			}"
		>
			<div class="library__album-head">
				<div class="library__artist-photo">
					<img
						v-if="artistPicture(openedArtist, artistTracks)"
						:src="artistPicture(openedArtist, artistTracks)!"
						alt=""
					/>
					<i v-else class="material-icons">person</i>
				</div>
				<div class="min-w-0">
					<p class="library__album-label">{{ t("library.artistLabel") }}</p>
					<h2
						class="library__album-title"
						:style="{ fontSize: heroTitleSize(openedArtist) }"
					>
						{{ openedArtist }}
					</h2>
					<p class="library__album-meta">
						{{ tracksLabel(artistTracks.length) }}
						<template v-if="artistAlbums.length">
							·
							{{
								artistAlbums.length === 1
									? t("library.oneAlbum")
									: t("library.albumsCount", { count: artistAlbums.length })
							}}</template
						>
					</p>
				</div>
			</div>

			<div class="library__actions">
				<button
					class="play-fab library__actions-play"
					:disabled="!artistTracks.length"
					:title="t('library.playAlbum')"
					:aria-label="t('library.playAlbum')"
					@click="artistTracks[0] && play(artistTracks[0], artistTracks)"
				>
					<i class="material-icons">play_arrow</i>
				</button>
				<button
					class="library__actions-icon"
					:disabled="!artistTracks.length"
					:title="t('library.playlists.add')"
					:aria-label="t('library.playlists.add')"
					@click="addToPlaylist($event, artistTracks)"
				>
					<i class="material-icons">add_circle_outline</i>
				</button>
				<button
					class="library__actions-icon"
					:title="t('artistPhoto.change')"
					:aria-label="t('artistPhoto.change')"
					@click.stop="changePhoto(openedArtist)"
				>
					<i class="material-icons">add_photo_alternate</i>
				</button>
				<button
					v-if="artistPhoto(openedArtist)"
					class="library__actions-icon"
					:title="t('artistPhoto.reset')"
					:aria-label="t('artistPhoto.reset')"
					@click.stop="resetPhoto(openedArtist)"
				>
					<i class="material-icons">restart_alt</i>
				</button>
			</div>

			<template v-if="artistAlbums.length">
				<h3 class="library__section-title">{{ t("library.albumsTitle") }}</h3>
				<div class="release-grid mb-8">
					<div
						v-for="album in artistAlbums"
						:key="album.key"
						class="release library__card"
					>
						<div class="library__cover" @click="openAlbum(album)">
							<img
								v-if="album.cover && coverSrc(album.cover)"
								:src="coverSrc(album.cover)!"
								:alt="album.name"
								loading="lazy"
								@error="onCoverError(album.cover)"
							/>
							<div v-else class="library__cover-placeholder">
								<i class="material-icons">album</i>
							</div>
							<button
								class="library__play"
								:title="t('library.playAlbum')"
								@click.stop="playAlbum(album)"
							>
								<i class="material-icons">play_arrow</i>
							</button>
						</div>
						<p
							class="primary-text cursor-pointer truncate font-bold"
							@click="openAlbum(album)"
						>
							{{ album.name }}
						</p>
						<p class="secondary-text">
							<template v-if="album.year">{{ album.year }} · </template
							>{{ tracksLabel(album.tracks.length) }}
						</p>
					</div>
				</div>
			</template>

			<h3 class="library__section-title">{{ t("library.tracksTitle") }}</h3>
			<table class="table--tracklist library__album-tracks table">
				<thead>
					<tr>
						<th style="width: 56px"></th>
						<th class="table__cell--left">{{ t("library.sortTitle") }}</th>
						<th class="table__cell--left">{{ t("library.album") }}</th>
						<th class="table__cell--center">{{ t("library.bpm") }}</th>
						<th class="table__cell--center">{{ t("library.key") }}</th>
						<th class="table__cell--center">
							<i
								class="material-icons"
								style="font-size: 18px; vertical-align: middle"
								>timer</i
							>
						</th>
						<th></th>
					</tr>
				</thead>
				<tbody>
					<tr
						v-for="track in artistTracks"
						:key="track.path"
						class="library__row library__row--clickable"
						:class="{ 'library__row--current': isCurrent(track) }"
						:title="track.path"
						@click="play(track, artistTracks)"
						@dblclick.stop="openInfo(track)"
					>
						<td>
							<div class="library__thumb-wrap">
								<img
									v-if="coverSrc(track)"
									:src="coverSrc(track)!"
									class="library__thumb"
									loading="lazy"
									alt=""
									@error="onCoverError(track)"
								/>
								<div v-else class="library__thumb library__cover-placeholder">
									<i class="material-icons" style="font-size: 18px"
										>music_note</i
									>
								</div>
								<span
									class="library__thumb-play"
									:class="{ 'is-current': isCurrent(track) }"
								>
									<i class="material-icons">{{
										isPlaying(track) ? "pause" : "play_arrow"
									}}</i>
								</span>
							</div>
						</td>
						<td class="library__cell">
							<b>{{ track.title || track.filename }}</b>
							<span v-if="isNew(track)" class="library__new ml-2">NEW</span>
							<div class="text-xs opacity-70">{{ track.artist }}</div>
						</td>
						<td class="library__cell">
							<span
								v-if="track.album"
								class="cursor-pointer opacity-75 hover:underline"
								@click.stop="openAlbum(groupAlbums([track])[0])"
								>{{ track.album }}</span
							>
							<span v-else class="opacity-50">—</span>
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
						<td>
							<div class="library__row-actions">
								<TrackActions :track="track" :queue="artistTracks" />
							</div>
						</td>
					</tr>
				</tbody>
			</table>
		</div>

		<template v-else-if="tracks.length">
			<BaseTabs v-if="!playlistOpen" ref="tabsEl" class="library__tabs">
				<BaseTab
					v-for="sec in sectionTabs"
					:key="sec.id"
					:class="{ active: section === sec.id }"
					@click="section = sec.id"
				>
					{{ sec.label }}
					<span
						v-if="sec.id === 'duplicates' && duplicates.length"
						class="library__tab-warn"
						:title="t('library.dupGroups', { count: duplicates.length })"
					></span>
				</BaseTab>
			</BaseTabs>

			<LibraryPlaylists
				v-if="section === 'playlists'"
				ref="playlistsRef"
				:tracks="tracks"
				@info="openInfo"
				@opened="playlistOpen = $event"
			/>

			<template v-else-if="section !== 'duplicates'">
				<div
					class="secondary-text library__toolbar flex items-center gap-3"
					:class="{ 'is-stuck': barStuck }"
				>
					<span v-if="albumMode">{{
						t("library.showingAlbums", {
							albums: albums.length,
							tracks: filtered.length,
						})
					}}</span>
					<span v-else-if="section === 'artists'">{{
						t("library.showingArtists", {
							artists: artistsList.length,
							tracks: filtered.length,
						})
					}}</span>
					<span v-else>{{
						t("library.showing", {
							shown: filtered.length,
							total: tracks.length,
						})
					}}</span>
					<button
						v-if="filtersActive"
						class="btn btn-flat library__link-btn"
						@click="resetFilters"
					>
						{{ t("library.resetFilters") }}
					</button>
					<button
						v-if="filters.key"
						class="library__active-chip"
						:title="t('library.resetFilters')"
						@click="filters.key = ''"
					>
						{{ t("library.key") }}: {{ activeKeyLabel }}
						<i class="material-icons">close</i>
					</button>
					<SortMenu
						v-if="
							view === 'grid' || section === 'albums' || section === 'artists'
						"
						:options="sortOptions"
						:model-value="activeSortKey"
						:dir="sortDir"
						@update:model-value="setActiveSortKey"
						@update:dir="sortDir = $event"
					/>
					<span class="library__view-toggle" role="group">
						<button
							:class="{ 'is-active': view === 'grid' }"
							:title="t('library.viewGrid')"
							:aria-pressed="view === 'grid'"
							@click="view = 'grid'"
						>
							<i class="material-icons">view_module</i>
						</button>
						<button
							:class="{ 'is-active': view === 'list' }"
							:title="t('library.viewList')"
							:aria-pressed="view === 'list'"
							@click="view = 'list'"
						>
							<i class="material-icons">view_list</i>
						</button>
					</span>
				</div>

				<div
					v-if="!filtered.length && section === 'favorites' && !favorites.size"
					class="library-empty"
				>
					<span class="library-empty__icon"
						><i class="material-icons">favorite</i></span
					>
					<p class="library-empty__title">{{ t("library.favEmptyTitle") }}</p>
					<p class="library-empty__text">{{ t("library.favEmptyText") }}</p>
				</div>
				<p
					v-else-if="!filtered.length"
					class="mt-10 text-center text-xl opacity-75"
				>
					{{ t("library.noResults") }}
				</p>

				<div class="library__results">
					<div ref="resultsBox" class="library__results-main">
						<!-- Ordinamento per album: si vedono gli album, non i singoli brani -->
						<template v-if="albumMode">
							<div v-if="view === 'grid'" class="release-grid">
								<div
									v-for="album in visibleAlbums"
									:key="album.key"
									class="release library__card"
								>
									<div class="library__cover" @click="openAlbum(album)">
										<img
											v-if="album.cover && coverSrc(album.cover)"
											:src="coverSrc(album.cover)!"
											:alt="album.name"
											loading="lazy"
											decoding="async"
											@error="onCoverError(album.cover)"
										/>
										<div v-else class="library__cover-placeholder">
											<i class="material-icons">album</i>
										</div>
										<button
											class="library__play"
											:title="t('library.playAlbum')"
											@click.stop="playAlbum(album)"
										>
											<i class="material-icons">play_arrow</i>
										</button>
									</div>
									<div class="library__card-badges">
										<span
											v-for="f in album.formats"
											:key="f"
											class="library__badge"
											:class="{
												'library__badge--lossless':
													f === 'FLAC' ||
													f === 'ALAC' ||
													f === 'WAV' ||
													f === 'AIFF',
											}"
											>{{ f }}</span
										>
										<span class="library__badge library__badge--muted">{{
											tracksLabel(album.tracks.length)
										}}</span>
									</div>
									<p
										class="primary-text cursor-pointer truncate font-bold"
										:title="album.name"
										@click="openAlbum(album)"
									>
										{{ album.name }}
									</p>
									<p class="secondary-text truncate">
										{{ album.artist || t("library.unknownArtist") }}
									</p>
									<p class="library__meta">
										<span v-if="album.year">{{ album.year }}</span>
										<span>{{ formatLongDuration(album.duration) }}</span>
									</p>
								</div>
							</div>
							<div v-else class="library__table-wrap">
								<table class="table--tracklist library__albums-table table">
									<thead>
										<tr>
											<th></th>
											<th class="table__cell--left">
												{{ t("library.album") }}
											</th>
											<th class="table__cell--left">
												{{ t("library.artist") }}
											</th>
											<th class="table__cell--center">
												{{ t("library.year") }}
											</th>
											<th class="table__cell--center">
												{{ t("library.tracks") }}
											</th>
											<th class="table__cell--center">
												{{ t("library.duration") }}
											</th>
											<th class="table__cell--center">
												{{ t("library.format") }}
											</th>
										</tr>
									</thead>
									<tbody>
										<tr
											v-for="album in visibleAlbums"
											:key="album.key"
											class="library__row library__row--clickable"
											@click="openAlbum(album)"
										>
											<td>
												<img
													v-if="album.cover && coverSrc(album.cover)"
													:src="coverSrc(album.cover)!"
													class="library__thumb"
													loading="lazy"
													alt=""
													@error="onCoverError(album.cover)"
												/>
												<div
													v-else
													class="library__thumb library__cover-placeholder"
												>
													<i class="material-icons" style="font-size: 18px"
														>album</i
													>
												</div>
											</td>
											<td class="library__cell font-bold">{{ album.name }}</td>
											<td class="library__cell">{{ album.artist || "—" }}</td>
											<td class="table__cell--center">
												{{ album.year || "—" }}
											</td>
											<td class="table__cell--center">
												{{ album.tracks.length }}
											</td>
											<td class="table__cell--center">
												{{ formatLongDuration(album.duration) }}
											</td>
											<td class="table__cell--center whitespace-nowrap">
												<span
													v-for="f in album.formats"
													:key="f"
													class="library__badge mx-0.5"
													>{{ f }}</span
												>
											</td>
										</tr>
									</tbody>
								</table>
							</div>
						</template>

						<!-- Artisti -->
						<template v-else-if="section === 'artists'">
							<div v-if="view === 'grid'" class="release-grid">
								<div
									v-for="artist in visibleArtists"
									:key="artist.name"
									class="release library__card library__artist-card"
								>
									<div
										class="library__cover library__cover--round"
										@click="openArtist(artist.name)"
									>
										<img
											v-if="artistPicture(artist.name, artist.tracks)"
											:src="artistPicture(artist.name, artist.tracks)!"
											:alt="artist.name"
											loading="lazy"
											decoding="async"
										/>
										<div v-else class="library__cover-placeholder">
											<i class="material-icons">person</i>
										</div>
										<button
											class="library__play"
											:title="t('library.player.play')"
											@click.stop="play(artist.tracks[0], artist.tracks)"
										>
											<i class="material-icons">play_arrow</i>
										</button>
									</div>
									<p
										class="primary-text cursor-pointer truncate font-bold"
										:title="artist.name"
										@click="openArtist(artist.name)"
									>
										{{ artist.name }}
									</p>
									<p class="secondary-text truncate">
										{{ artistMeta(artist) }}
									</p>
								</div>
							</div>
							<div v-else class="library__table-wrap">
								<table class="table--tracklist library__albums-table table">
									<thead>
										<tr>
											<th></th>
											<th class="table__cell--left">
												{{ t("library.artist") }}
											</th>
											<th class="table__cell--center">
												{{ t("library.tracks") }}
											</th>
											<th class="table__cell--center">
												{{ t("library.albumsTitle") }}
											</th>
											<th class="table__cell--center">
												{{ t("library.duration") }}
											</th>
										</tr>
									</thead>
									<tbody>
										<tr
											v-for="artist in visibleArtists"
											:key="artist.name"
											class="library__row library__row--clickable"
											@click="openArtist(artist.name)"
										>
											<td>
												<img
													v-if="artistPicture(artist.name, artist.tracks)"
													:src="artistPicture(artist.name, artist.tracks)!"
													class="library__thumb library__thumb--round"
													loading="lazy"
													alt=""
												/>
												<div
													v-else
													class="library__thumb library__thumb--round library__cover-placeholder"
												>
													<i class="material-icons" style="font-size: 18px"
														>person</i
													>
												</div>
											</td>
											<td class="library__cell font-bold">{{ artist.name }}</td>
											<td class="table__cell--center">
												{{ artist.tracks.length }}
											</td>
											<td class="table__cell--center">
												{{ artist.albums || "—" }}
											</td>
											<td class="table__cell--center">
												{{ formatLongDuration(artist.duration) }}
											</td>
										</tr>
									</tbody>
								</table>
							</div>
						</template>

						<!-- Vista copertine -->
						<div v-else-if="view === 'grid'" class="release-grid library__grid">
							<div
								v-for="track in visible"
								:key="track.path"
								class="release library__card"
							>
								<!-- copertina pulita: solo il pulsante play al passaggio del mouse -->
								<div class="library__cover" @dblclick="openInfo(track)">
									<img
										v-if="coverSrc(track)"
										:src="coverSrc(track)!"
										:alt="track.album || track.title"
										loading="lazy"
										decoding="async"
										@error="onCoverError(track)"
									/>
									<div v-else class="library__cover-placeholder">
										<i class="material-icons">music_note</i>
									</div>
									<button
										v-if="track.id"
										class="library__play"
										:class="{ 'is-current': isCurrent(track) }"
										:title="t('globals.play_hint')"
										@click.stop="playTrack(track)"
									>
										<i class="material-icons">{{
											isPlaying(track) ? "pause" : "play_arrow"
										}}</i>
									</button>
								</div>
								<!-- tag subito sotto la copertina -->
								<div class="library__card-badges">
									<div class="library__card-badges__tags">
										<span
											v-if="appInfoStore.showFormatTag"
											class="library__badge"
											:class="{ 'library__badge--lossless': track.lossless }"
										>
											{{ track.codec
											}}<template v-if="track.bitrate && !track.lossless">
												· {{ track.bitrate }}</template
											>
										</span>
										<span
											v-if="appInfoStore.showKeyTag && track._camelot"
											class="library__badge cursor-pointer"
											:style="keyStyle(track._camelot)"
											:title="keyLabel(track)"
											@click="filterByKey(track)"
										>
											{{ keyLabel(track) }}
										</span>
										<span
											v-if="
												appInfoStore.showQualityTag &&
												track.quality_score != null
											"
											class="library__badge"
											:style="{
												backgroundColor: scoreColor(track.quality_score),
											}"
											:title="
												t('library.qualityScore') +
												': ' +
												(track.quality_verdict || '')
											"
										>
											{{ track.quality_score }}
										</span>
										<span v-if="isNew(track)" class="library__new">NEW</span>
									</div>
								</div>
								<!-- stems: una riga a sé, come nelle card della pagina Stems -->
								<div class="library__card-stems">
									<span
										v-for="dot in stemDots(track)"
										:key="dot.role"
										class="library__badge library__badge--stem"
										:class="{ 'is-missing': !dot.ready }"
										:style="{ '--stem': dot.color }"
										:title="stemTitle(dot)"
										>{{ STEM_TAG[dot.role] }}</span
									>
								</div>
								<div class="library__card-title">
									<p
										class="primary-text cursor-pointer truncate font-bold"
										:title="track.title"
										@click="openInfo(track)"
									>
										{{ track.title || track.filename }}
									</p>
									<TrackActions :track="track" :queue="filtered" small />
								</div>
								<p class="secondary-text truncate" :title="track.artist">
									<template
										v-for="(a, ai) in splitArtists(track.artist)"
										:key="a"
									>
										<span class="library__artist-link" @click="openArtist(a)">{{
											a
										}}</span
										><template v-if="ai < splitArtists(track.artist).length - 1"
											>,
										</template>
									</template>
									<template v-if="!track.artist">{{
										t("library.unknownArtist")
									}}</template>
								</p>
								<p class="library__meta">
									<span v-if="appInfoStore.showBpmTag && track.bpm"
										><b>{{ formatBpm(track.bpm) }}</b> BPM</span
									>
									<span v-if="track.duration">{{
										formatDuration(track.duration)
									}}</span>
								</p>
							</div>
						</div>

						<!-- Vista elenco: # · titolo con artisti sotto · colonne secondarie in grigio -->
						<div v-else-if="filtered.length" class="library__table-wrap">
							<table class="sp-tracks table">
								<colgroup>
									<col class="sp-w-num" />
									<col />
									<col class="sp-w-album col-album" />
									<col class="sp-w-bpm" />
									<col class="sp-w-key" />
									<col class="sp-w-format" />
									<col class="sp-w-stems" />
									<col class="sp-w-added col-added" />
									<col class="sp-w-time" />
									<col class="sp-w-actions" />
								</colgroup>
								<thead>
									<tr>
										<th class="sp-tracks__num">#</th>
										<th
											class="cursor-pointer"
											:class="sortClass('title')"
											@click="setSort('title')"
										>
											{{ t("library.sortTitle") }}
										</th>
										<th
											class="col-album cursor-pointer"
											:class="sortClass('album')"
											@click="setSort('album')"
										>
											{{ t("library.album") }}
										</th>
										<th
											class="sp-tracks__c cursor-pointer"
											:class="sortClass('bpm')"
											@click="setSort('bpm')"
										>
											{{ t("library.bpm") }}
										</th>
										<th
											class="sp-tracks__c cursor-pointer"
											:class="sortClass('musical_key')"
											@click="setSort('musical_key')"
										>
											{{ t("library.key") }}
										</th>
										<th
											class="sp-tracks__c cursor-pointer"
											:class="sortClass('codec')"
											@click="setSort('codec')"
										>
											{{ t("library.format") }}
										</th>
										<th class="sp-tracks__c">Stems</th>
										<th
											class="col-added cursor-pointer"
											:class="sortClass('added_at')"
											@click="setSort('added_at')"
										>
											{{ t("library.sortAdded") }}
										</th>
										<th
											class="sp-tracks__r cursor-pointer"
											:class="sortClass('duration')"
											:title="t('library.duration')"
											@click="setSort('duration')"
										>
											<i class="material-icons sp-tracks__clock">schedule</i>
										</th>
										<th></th>
									</tr>
								</thead>
								<tbody>
									<tr
										v-for="(track, i) in visible"
										:key="track.path"
										class="library__row"
										:class="{ 'library__row--current': isCurrent(track) }"
										:title="track.path"
										@dblclick="playTrack(track)"
									>
										<td class="sp-tracks__num library__num">
											<span class="library__num-text">{{ i + 1 }}</span>
											<span
												v-if="isPlaying(track)"
												class="library__eq"
												aria-hidden="true"
												><i /><i /><i /><i
											/></span>
											<button
												class="library__num-play sp-tracks__play"
												:title="t('globals.play_hint')"
												@click.stop="playTrack(track)"
											>
												<i class="material-icons">{{
													isPlaying(track) ? "pause" : "play_arrow"
												}}</i>
											</button>
										</td>
										<td>
											<div class="sp-title">
												<img
													v-if="coverSrc(track)"
													:src="coverSrc(track)!"
													class="sp-title__img"
													loading="lazy"
													alt=""
													@error="onCoverError(track)"
												/>
												<span
													v-else
													class="sp-title__img library__cover-placeholder"
													><i class="material-icons">music_note</i></span
												>
												<div class="sp-title__text">
													<span class="sp-title__name">
														{{ track.title || track.filename }}
														<span v-if="isNew(track)" class="library__new ml-1"
															>NEW</span
														>
													</span>
													<span class="sp-title__sub">
														<template
															v-for="(a, ai) in splitArtists(track.artist)"
															:key="a"
														>
															<span
																class="sp-link"
																@click.stop="openArtist(a)"
																>{{ a }}</span
															><template
																v-if="
																	ai < splitArtists(track.artist).length - 1
																"
																>,
															</template>
														</template>
														<template v-if="!track.artist">{{
															t("library.unknownArtist")
														}}</template>
													</span>
												</div>
											</div>
										</td>
										<td class="col-album">{{ track.album || "—" }}</td>
										<td
											class="sp-tracks__c"
											:title="
												track.bpm_source === 'analysis'
													? t('library.detectedHint')
													: ''
											"
										>
											{{ formatBpm(track.bpm) }}
										</td>
										<td class="sp-tracks__c">
											<span
												v-if="track._camelot"
												class="sp-link"
												:title="
													track.key_source === 'analysis'
														? t('library.detectedHint')
														: track.musical_key
												"
												@click.stop="filterByKey(track)"
												>{{ keyLabel(track) }}</span
											>
											<template v-else>{{ track.musical_key || "—" }}</template>
										</td>
										<td
											class="sp-tracks__c"
											:class="{ 'sp-tracks__lossless': track.lossless }"
											:title="formatDetails(track)"
										>
											{{ track.codec }}
										</td>
										<td class="sp-tracks__c">
											<span class="library__stem-tags">
												<span
													v-for="dot in stemDots(track)"
													:key="dot.role"
													class="library__badge library__badge--stem"
													:class="{ 'is-missing': !dot.ready }"
													:style="{ '--stem': dot.color }"
													:title="stemTitle(dot)"
													>{{ STEM_TAG[dot.role] }}</span
												>
											</span>
										</td>
										<td class="col-added">{{ addedAgo(track.added_at) }}</td>
										<td class="sp-tracks__r">
											{{ formatDuration(track.duration) }}
										</td>
										<td>
											<div class="library__row-actions">
												<TrackActions :track="track" :queue="filtered" />
											</div>
										</td>
									</tr>
								</tbody>
							</table>
						</div>
					</div>
					<!-- indice alfabetico: salta al primo elemento che inizia con la lettera -->
					<nav
						v-if="showAz"
						class="az-index"
						:aria-label="t('library.azIndex')"
					>
						<button
							v-for="l in AZ_LETTERS"
							:key="l"
							class="az-index__letter"
							:class="{ 'is-active': activeLetter === l }"
							:disabled="!azFirst.has(l)"
							@click="jumpToLetter(l)"
						>
							{{ l }}
						</button>
					</nav>
				</div>

				<div ref="sentinel" class="h-px"></div>
				<div v-if="remainingItems > 0" class="my-6 text-center">
					<button
						class="btn btn-flat library__btn library__btn--outline"
						@click="showMore"
					>
						{{ t("library.showMore", { count: remainingItems }) }}
					</button>
				</div>
			</template>

			<!-- Duplicati: l'utente sceglie cosa spostare -->
			<p
				v-else-if="!duplicates.length"
				class="mt-10 text-center text-xl opacity-75"
			>
				<i class="material-icons align-middle">done</i>
				{{ t("library.noDuplicates") }}
			</p>
			<template v-else>
				<p class="secondary-text mb-4">{{ t("library.dupHint") }}</p>
				<div class="library__dup-actions mb-6">
					<button
						class="btn btn-flat library__btn library__btn--outline"
						@click="selectSuggested"
					>
						<i class="material-icons">done_all</i>
						{{ t("library.selectSuggested") }}
					</button>
					<button
						class="btn btn-flat library__btn library__btn--outline"
						:disabled="!dupSelected.size"
						@click="dupSelected.clear()"
					>
						<i class="material-icons">clear</i>
						{{ t("library.clearSelection") }}
					</button>
					<button
						class="btn btn-primary library__btn ml-auto"
						:disabled="movingDuplicates || !dupSelected.size"
						@click="moveDuplicates"
					>
						<i class="material-icons">move_to_inbox</i>
						{{ t("library.moveSelected", { count: dupSelected.size }) }}
					</button>
				</div>

				<div v-for="group in duplicates" :key="group.key" class="mb-6">
					<div class="mb-2 flex items-center justify-between gap-3">
						<p class="truncate font-bold">
							{{ group.tracks[0].artist || t("library.unknownArtist") }} –
							{{ group.tracks[0].title }}
						</p>
						<button
							class="btn btn-flat library__link-btn whitespace-nowrap"
							@click="ignoreGroup(group)"
						>
							{{ t("library.notDuplicate") }}
						</button>
					</div>
					<table class="table--tracklist library__dup-table table">
						<colgroup>
							<col style="width: 40px" />
							<col style="width: 46px" />
							<col />
							<col style="width: 64px" />
							<col style="width: 74px" />
							<col style="width: 86px" />
							<col style="width: 74px" />
							<col style="width: 104px" />
							<col style="width: 72px" />
						</colgroup>
						<thead>
							<tr>
								<th></th>
								<th></th>
								<th class="table__cell--left">{{ t("library.sortTitle") }}</th>
								<th class="table__cell--center">
									<i
										class="material-icons"
										style="font-size: 18px; vertical-align: middle"
										>timer</i
									>
								</th>
								<th class="table__cell--center">{{ t("library.format") }}</th>
								<th class="table__cell--right">{{ t("library.bitrate") }}</th>
								<th class="table__cell--center">
									{{ t("library.qualityScore") }}
								</th>
								<th class="table__cell--right">{{ t("library.size") }}</th>
								<th></th>
							</tr>
						</thead>
						<tbody>
							<tr
								v-for="(track, i) in group.tracks"
								:key="track.path"
								:title="track.path"
								class="library__row library__row--clickable"
								:class="{
									'library__dup-row--selected': dupSelected.has(track.path),
								}"
								@click="toggleDup(track)"
							>
								<td class="table__cell--center">
									<input
										type="checkbox"
										:checked="dupSelected.has(track.path)"
										@click.stop="toggleDup(track)"
									/>
								</td>
								<td>
									<div class="library__thumb-wrap">
										<img
											v-if="coverSrc(track)"
											:src="coverSrc(track)!"
											class="library__thumb"
											alt=""
											@error="onCoverError(track)"
										/>
										<div
											v-else
											class="library__thumb library__cover-placeholder"
										>
											<i class="material-icons" style="font-size: 18px"
												>music_note</i
											>
										</div>
										<button
											v-if="track.id"
											class="library__thumb-play"
											:class="{ 'is-current': isCurrent(track) }"
											:title="t('globals.play_hint')"
											@click.stop="playTrack(track, group.tracks)"
										>
											<i class="material-icons">{{
												isPlaying(track) ? "pause" : "play_arrow"
											}}</i>
										</button>
									</div>
								</td>
								<td class="library__cell library__dup-title">
									<div class="library__dup-title-row">
										<b class="truncate">{{ track.title }}</b>
										<span v-if="i === 0" class="tag">{{
											t("library.suggestedKeep")
										}}</span>
									</div>
									<div class="truncate text-xs opacity-60">
										{{ track.album || t("library.noAlbum") }} ·
										{{ track.filename }}
									</div>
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
								<td class="table__cell--right">
									{{ track.bitrate ? track.bitrate + " kbps" : "—" }}
								</td>
								<td class="table__cell--center">
									<span
										v-if="track.quality_score != null"
										class="library__badge"
										:style="{
											backgroundColor: scoreColor(track.quality_score),
										}"
										:title="track.quality_verdict"
										>{{ track.quality_score }}</span
									>
									<span v-else class="opacity-50">—</span>
								</td>
								<td class="table__cell--right whitespace-nowrap">
									{{ formatSize(track.size) }}
								</td>
								<td>
									<div class="library__row-actions">
										<button
											class="library__row-btn"
											:title="t('library.info.open')"
											@click.stop="openInfo(track)"
										>
											<i class="material-icons">info</i>
										</button>
									</div>
								</td>
							</tr>
						</tbody>
					</table>
				</div>
			</template>
		</template>

		<!-- Pannello info brano -->
		<LibraryTrackInfo
			v-if="infoTrack"
			:track="infoTrack"
			:queue="
				openedAlbum
					? openedAlbum.tracks
					: openedArtist
						? artistTracks
						: filtered
			"
			:cover-src="coverSrc(infoTrack)"
			:key-name="keyLabel(infoTrack)"
			:key-style="keyStyle(infoTrack._camelot)"
			@close="infoTrack = null"
			@quality="onQualitySaved"
			@cover-error="onCoverError(infoTrack)"
		/>
	</div>
</template>

<style>
/* stile della Libreria: classi con prefisso library__, condivise con i componenti in components/library */
.library__path {
	max-width: 40rem;
	overflow: hidden;
	text-overflow: ellipsis;
	white-space: nowrap;
}

.library__btn {
	display: inline-flex;
	align-items: center;
	gap: 0.375rem;
}
.library__btn .material-icons {
	font-size: 18px;
}
.btn.library__btn--outline {
	border-color: var(--table-highlight);
}
.btn.library__btn--outline:hover:not([disabled]) {
	border-color: var(--foreground);
}
.btn.library__icon-btn {
	display: flex;
	align-items: center;
	justify-content: center;
	height: 3rem;
	min-width: 3rem;
	border: 0;
	border-radius: 4px;
	background: var(--secondary-background);
	color: var(--foreground);
}
.btn.library__icon-btn:hover {
	color: var(--primary-ink);
}
.btn.library__link-btn {
	height: auto;
	padding: 0;
	color: var(--primary-ink);
	text-transform: none;
}
.library__row-btn {
	display: flex;
	align-items: center;
	border: 0;
	background: none;
	color: var(--foreground);
	opacity: 0;
	cursor: pointer;
	transition: opacity 0.2s ease;
}
.library__row:hover .library__row-btn {
	opacity: 0.6;
}
.library__row-btn:hover {
	opacity: 1 !important;
	color: var(--primary-ink);
}

.library__progress {
	height: 4px;
	border-radius: 2px;
	background: var(--secondary-background);
	overflow: hidden;
}
.library__progress-bar {
	height: 100%;
	background: var(--primary-color);
	transition: width 0.25s ease;
}

.library {
	/* quanto l'header delle pagine deve sbordare per toccare i lati del pannello */
	--bleed-x: calc(1.5rem + 10px);
	--bleed-top: 1.25rem;
	padding: 0 10px;
}
.library__search {
	position: relative;
}
.library__search input[type="text"] {
	padding-left: 3rem;
}
.library__search-icon {
	position: absolute;
	left: 0.875rem;
	top: 50%;
	transform: translateY(-50%);
	opacity: 0.5;
	pointer-events: none;
}
/* indice alfabetico verticale (colonna sticky accanto ai risultati) */
/* schede e barra fisse in alto, a tutta larghezza del pannello */
.library .library__tabs {
	position: sticky;
	top: 0;
	z-index: 12;
	margin: 1.25rem calc(-1 * var(--bleed-x)) 0;
	padding: 0.75rem var(--bleed-x) 0.5rem;
	background: var(--main-background);
}
.library .library__toolbar {
	position: sticky;
	top: var(--lib-tabs-h, 0px);
	z-index: 11;
	margin: 0 calc(-1 * var(--bleed-x)) 1rem;
	padding: 0.5rem var(--bleed-x);
	background: var(--main-background);
	transition: box-shadow 150ms ease;
}
.library .library__toolbar.is-stuck {
	box-shadow: 0 8px 12px -10px rgba(0, 0, 0, 0.7);
}
/* l'elemento raggiunto con l'indice si ferma sotto la barra, non dietro */
.library .release-grid > * {
	scroll-margin-top: calc(var(--lib-bar-h, 0px) + 12px);
}
/* indice alfabetico: colonna a destra dei risultati, larga quanto il pulsante
   della vista elenco che le sta sopra; scorre con la pagina e si ferma sotto la barra */
.library.library--az .library__results {
	display: grid;
	grid-template-columns: minmax(0, 1fr) 32px;
	column-gap: 4px;
	align-items: start;
}
.az-index {
	position: sticky;
	top: calc(var(--lib-bar-h, 0px) + 8px);
	z-index: 5;
	display: flex;
	flex-direction: column;
	justify-content: space-between;
	width: 32px;
	height: clamp(351px, calc(100vh - 340px), 594px);
}
.az-index__letter {
	flex: 1 1 0;
	min-height: 0;
	padding: 0;
	border: 0;
	background: transparent;
	color: var(--muted-foreground);
	font-size: 0.6875rem;
	font-weight: 700;
	line-height: 1;
	cursor: pointer;
	transition:
		color 100ms ease,
		transform 100ms ease;
}
.az-index__letter:hover:not(:disabled) {
	color: var(--primary-ink);
	transform: scale(1.35);
}
.az-index__letter.is-active {
	color: var(--primary-ink);
}
.az-index__letter:disabled {
	opacity: 0.3;
	cursor: default;
}
/* filtro tonalità attivo (clic sulla tonalità di un brano) */
.library__active-chip {
	display: inline-flex;
	align-items: center;
	gap: 4px;
	height: 28px;
	padding: 0 8px 0 12px;
	border: 0;
	border-radius: 9999px;
	background: var(--chip-active-bg);
	color: var(--chip-active-fg);
	font-size: 0.8125rem;
	cursor: pointer;
}
.library__active-chip .material-icons {
	font-size: 16px;
}
.library .sort-menu + .library__view-toggle {
	margin-left: 0;
}
/* con l'indice alfabetico i pulsanti della vista entrano nella sua colonna:
   l'icona dell'elenco sta esattamente sopra le lettere */

.library__inline-check {
	display: inline-flex;
	align-items: center;
	gap: 0.125rem;
	text-transform: none;
	letter-spacing: 0;
	font-weight: 600;
	cursor: pointer;
}
.library__inline-check input[type="checkbox"] {
	margin: 0 2px 0 0;
	padding: 0;
	width: 1rem;
	height: 1rem;
	background-color: var(--secondary-background);
	border: 0;
	border-radius: 4px;
	appearance: none;
	cursor: pointer;
}
.library__inline-check input[type="checkbox"]:checked {
	background-color: var(--primary-color);
	padding: 0;
	background-image: var(--checkbox-check);
	background-position: center center;
	background-size: 60% 60%;
	background-repeat: no-repeat;
}

/* Copertine */
/* nella Libreria la scheda occupa tutta la colonna (che segue lo zoom) */
.release.library__card {
	width: auto;
	min-width: 0;
}
.library__cover {
	position: relative;
	aspect-ratio: 1 / 1;
	width: 100%;
	margin-bottom: 0.75rem;
	border-radius: 0.5rem;
	overflow: hidden;
	background: var(--secondary-background);
	box-shadow: 0 4px 16px rgba(0, 0, 0, 0.3);
	transition: box-shadow 200ms ease;
}
.library__card:hover .library__cover {
	box-shadow: 0 8px 28px rgba(0, 0, 0, 0.5);
}
.library__cover img {
	display: block;
	width: 100%;
	height: 100%;
	object-fit: cover;
	transition: opacity 0.5s ease;
}
.library__cover:hover img {
	opacity: 0.75;
}
.library__cover-placeholder {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 100%;
	height: 100%;
	background: var(--secondary-background);
}
.library__cover-placeholder .material-icons {
	font-size: 48px;
	opacity: 0.3;
}

/* pulsante play centrale e pulsante info */
.library__play {
	position: absolute;
	bottom: 0.5rem;
	right: 0.5rem;
	transform: translateY(4px);
	display: flex !important;
	align-items: center;
	justify-content: center;
	width: 2.75rem;
	height: 2.75rem;
	padding: 0;
	border: 0;
	border-radius: 9999px;
	background: var(--primary-color);
	color: var(--primary-text, #000);
	opacity: 0;
	cursor: pointer;
	user-select: none;
	box-shadow: 0 4px 12px rgba(0, 0, 0, 0.5);
	transition:
		opacity 150ms ease,
		transform 150ms ease;
}
.library__play:hover {
	transform: translateY(4px) scale(1.05);
}
.library__cover:hover .library__play,
.library__play.is-current {
	opacity: 1;
	transform: translateY(0);
}
/* icona info: si usa direttamente il cerchio dell'icona Material, così è perfettamente rotondo */
.library__info-btn {
	position: absolute;
	top: 0.375rem;
	right: 0.375rem;
	display: grid;
	place-items: center;
	width: 26px;
	height: 26px;
	padding: 0;
	border: 0;
	background: none;
	color: #fff;
	opacity: 0;
	cursor: pointer;
	filter: drop-shadow(0 1px 2px rgba(0, 0, 0, 0.6));
	transition:
		opacity 0.3s ease,
		color 0.2s ease;
}
.library__info-btn .material-icons {
	display: block;
	width: 26px;
	height: 26px;
	font-size: 26px;
	line-height: 26px;
}
.library__cover:hover .library__info-btn {
	opacity: 1;
}
.library__info-btn:hover {
	color: var(--primary-ink);
}

.library__badges {
	position: absolute;
	left: 0.375rem;
	bottom: 0.375rem;
	display: flex;
	gap: 0.25rem;
}
.library__badge {
	display: inline-block;
	padding: 2px 5px;
	border-radius: 3px;
	background: rgba(0, 0, 0, 0.7);
	color: #fff;
	font-size: 10px;
	font-weight: 700;
	letter-spacing: 0.02em;
	white-space: nowrap;
}
.library__badge--lossless {
	background: var(--primary-color);
	color: var(--primary-text);
}
.library__badge--inline {
	font-size: 11px;
}

.library__meta {
	display: flex;
	flex-wrap: nowrap;
	align-items: center;
	gap: 0.5rem;
	white-space: nowrap;
	min-height: 20px;
	font-size: 0.75rem;
	color: var(--muted-foreground);
}

/* Elenco */
.library__dup-table td {
	height: 48px;
}
.library__table-wrap {
	container-type: inline-size;
	overflow-x: auto;
}
.library__table {
	table-layout: fixed;
	width: 100%;
	min-width: 34rem;
}
.library__table th,
.library__table td {
	padding-left: 6px !important;
	padding-right: 6px !important;
	overflow: hidden;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.library__table td {
	height: 56px;
}
.library__row--current b {
	color: var(--primary-ink);
}
/* larghezze: titolo/artista/album si dividono lo spazio rimasto */
.w-thumb {
	width: 46px;
}
.w-title {
	width: 30%;
}
.w-artist {
	width: 20%;
}
.w-album {
	width: 18%;
}
.w-bpm {
	width: 56px;
}
.w-key {
	width: 82px;
}
.w-time {
	width: 54px;
}
.w-format {
	width: 66px;
}
.w-kbps {
	width: 54px;
}
.w-quality {
	width: 72px;
}
.w-size {
	width: 78px;
}
.w-info {
	width: 64px;
}
/* finestra stretta: nascondo prima dimensione e album, poi kbps e qualità */
@container (max-width: 1050px) {
	.col-size {
		display: none;
	}
}
@container (max-width: 900px) {
	.col-album {
		display: none;
	}
}
@container (max-width: 720px) {
	.col-kbps,
	.col-quality {
		display: none;
	}
}
.library__thumb-wrap {
	position: relative;
	width: 40px;
	height: 40px;
}
.library__thumb {
	display: block;
	width: 40px;
	height: 40px;
	border-radius: 4px;
	object-fit: cover;
}
.library__thumb.library__cover-placeholder .material-icons {
	font-size: 18px;
}
.library__thumb-play {
	position: absolute;
	inset: 0;
	padding: 0;
	border: 0;
	display: flex !important;
	align-items: center;
	justify-content: center;
	border-radius: 3px;
	background: rgba(0, 0, 0, 0.55);
	color: #fff;
	opacity: 0;
	cursor: pointer;
	user-select: none;
	transition: opacity 0.2s ease;
}
.library__row:hover .library__thumb-play,
.library__thumb-play.is-current {
	opacity: 1;
}
.library__thumb-play .material-icons {
	font-size: 20px;
}

/* elenco album */
.library__albums-table {
	width: 100%;
}
.library__albums-table td {
	height: 48px;
}

.library__album-tracks {
	width: 100%;
}
.library__album-tracks td {
	height: 56px;
}
.library__album-tracks b {
	font-size: 1rem;
	font-weight: 400;
	color: var(--foreground);
}
.library__row--current b {
	color: var(--primary-ink);
}
.library__num {
	position: relative;
	width: 3rem;
	text-align: center;
	opacity: 0.8;
}
.library__num-play {
	display: none !important;
	font-size: 20px;
}
.library__row:hover .library__num-text,
.library__row--current .library__num-text {
	display: none;
}
.library__row:hover .library__num-play,
.library__row--current .library__num-play {
	display: inline-block !important;
	color: var(--primary-ink);
}
/* righe cliccabili senza la sottolineatura di .cursor-pointer */
.library__row--clickable {
	cursor: pointer;
}
.library__row--current b {
	color: var(--primary-ink);
}
.library__cell {
	overflow: hidden;
	text-overflow: ellipsis;
	white-space: nowrap;
}

/* Duplicati */
.library__dup-actions {
	display: flex;
	flex-wrap: wrap;
	align-items: center;
	gap: 0.5rem;
}
.library__dup-row--selected td {
	background: color-mix(in srgb, var(--primary-color) 18%, transparent);
}
.library__dup-row--selected .library__dup-title b {
	text-decoration: line-through;
	opacity: 0.8;
}
.library__dup-title-row {
	display: flex;
	align-items: center;
	gap: 0.4rem;
	min-width: 0;
}
.library__dup-title-row b {
	min-width: 0;
}
.library__dup-title-row .tag {
	flex: 0 0 auto;
	display: inline-flex;
	align-items: center;
	white-space: nowrap;
	line-height: 1.4;
}

/* zoom: dimensione delle schede e delle righe (variabili impostate sulla radice .library) */
/* griglia giustificata: lo zoom fissa la larghezza minima, le schede si allargano fino a riempire la riga */
.library .release-grid {
	grid-template-columns: repeat(
		auto-fill,
		minmax(min(var(--lib-card, 215px), 100%), 1fr)
	);
	gap: 1.5rem 1.25rem;
}
/* foto artista tonda: si ritaglia la foto, non il riquadro, così il tasto play
   resta intero e si appoggia sul bordo del cerchio */
.library__cover--round {
	border-radius: 50%;
	overflow: visible;
}
.library__cover--round > img,
.library__cover--round > .library__cover-placeholder {
	border-radius: 50%;
}
.library__cover--round:hover img {
	opacity: 1;
}
.library__cover--round .library__play {
	right: 4%;
	bottom: 4%;
}
.library__artist-card:hover .library__play {
	opacity: 1;
	transform: translateY(0);
}
.library__artist-card:hover .library__play:hover {
	transform: scale(1.05);
}
.library__artist-card {
	text-align: center;
}
.library__thumb--round {
	border-radius: 50%;
}
.library__badge--muted {
	background: var(--table-highlight);
	color: var(--foreground);
}
.library__view-toggle {
	display: inline-flex;
	gap: 2px;
	margin-left: auto;
}
.library .library__view-toggle button {
	display: inline-flex;
	align-items: center;
	justify-content: center;
	width: 32px;
	height: 32px;
	min-height: 0;
	margin: 0;
	padding: 0;
	border: 0;
	border-radius: 9999px;
	background: transparent;
	color: var(--muted-foreground);
	transition:
		color 0.15s,
		background 0.15s;
}
.library .library__view-toggle button:hover {
	color: var(--foreground);
	background: var(--secondary-background);
}
.library .library__view-toggle button.is-active {
	color: var(--primary-ink);
}
.library__view-toggle .material-icons {
	font-size: 20px;
}
.library__card-badges {
	display: flex;
	flex-wrap: nowrap;
	align-items: center;
	overflow: hidden;
	min-height: 18px;
	margin: 0 0 0.4rem;
	gap: 0.25rem;
}
.library__card-badges .library__badge {
	font-size: 10px;
	flex-shrink: 0;
}
/* I tag (codec/key/quality/NEW) restano a sinistra, alla loro larghezza
   naturale; i pallini degli stems prendono tutto lo spazio che resta e si
   centrano al suo interno, invece di stare appiccicati subito dopo
   l'ultimo tag. */
.library__card-badges__tags {
	display: flex;
	align-items: center;
	flex-shrink: 0;
	gap: 0.25rem;
	min-width: 0;
	overflow: hidden;
}
.library__card-badges__stems {
	display: flex;
	align-items: center;
	justify-content: center;
	flex: 1 1 auto;
	min-width: 0;
	gap: 0.25rem;
}
.library__card-stems {
	display: flex;
	gap: 4px;
	margin: 0 0 0.4rem;
}
.library__card-stems .library__badge {
	font-size: 10px;
}
.library__card-title {
	display: flex;
	align-items: center;
	gap: 0.25rem;
	min-width: 0;
}
.library__card-title .primary-text {
	flex: 1;
	min-width: 0;
	margin: 0;
}
.library__table td {
	height: var(--lib-row, 48px) !important;
}
.library__table .library__thumb-wrap,
.library__table .library__thumb {
	width: var(--lib-thumb, 32px);
	height: var(--lib-thumb, 32px);
}
.library__table .w-thumb {
	width: calc(var(--lib-thumb, 32px) + 14px);
}
.library__tab-warn {
	display: inline-block;
	width: 7px;
	height: 7px;
	margin-left: 0.4rem;
	border-radius: 9999px;
	background: var(--primary-color);
	vertical-align: middle;
}
/* stems disponibili: una targhetta per stem, bordata nel suo colore (come
   nella pagina Stems) */
.library__badge--stem {
	padding: 1px 4px;
	border: 1px solid var(--stem);
	background: transparent;
	color: var(--stem);
}
.library__album-tracks .library__badge--stem,
.sp-tracks .library__badge--stem {
	background: transparent !important;
	color: var(--stem);
}
.library__stem-tags {
	display: inline-flex;
	gap: 4px;
}
/* stem che manca: grigio e tenue, come nella pagina Stems */
.library .library__badge--stem.is-missing {
	border-color: color-mix(in srgb, var(--muted-foreground) 45%, transparent);
	color: var(--muted-foreground);
}
/* tag NEW */
.library__new {
	display: inline-block;
	padding: 1px 5px;
	border-radius: 3px;
	background: #f59e0b;
	color: #111;
	font-size: 10px;
	font-weight: 800;
	letter-spacing: 0.04em;
	vertical-align: middle;
}
.library__new--corner {
	position: absolute;
	top: 0.375rem;
	left: 0.375rem;
}

/* pulsanti in alto a destra sulla copertina: icone Material con ombra, senza sfondo */
.library__corner-btns {
	position: absolute;
	top: 0.3rem;
	right: 0.3rem;
	display: flex;
	gap: 0.15rem;
	opacity: 0;
	transition: opacity 0.3s ease;
}
.library__cover:hover .library__corner-btns {
	opacity: 1;
}
.library__corner-btn {
	display: grid;
	place-items: center;
	width: 26px;
	height: 26px;
	padding: 0;
	border: 0;
	background: none;
	color: #fff;
	cursor: pointer;
	filter: drop-shadow(0 1px 2px rgba(0, 0, 0, 0.7));
}
.library__corner-btn .material-icons {
	display: block;
	width: 26px;
	height: 26px;
	font-size: 26px;
	line-height: 26px;
}
.library__corner-btn:hover {
	color: var(--primary-ink);
}

.library__row-actions {
	display: flex;
	justify-content: flex-end;
	gap: 2px;
}
.library__row-btn .material-icons {
	font-size: 20px;
}
.library__artist-link {
	cursor: pointer;
}
.library__artist-link:hover {
	text-decoration: underline;
}

/* duplicati */
.library__dup-table {
	width: 100%;
	table-layout: fixed;
}
.library__dup-table th,
.library__dup-table td {
	padding-left: 6px !important;
	padding-right: 6px !important;
	overflow: hidden;
	text-overflow: ellipsis;
	white-space: nowrap;
}

/* pagina artista */
.library__section-title {
	margin: 1rem 0 1rem;
	font-size: 1.5rem;
	font-weight: 700;
}
</style>

<style>
/* Libreria full-width */
#container.container--wide {
	max-width: none;
	padding: 1.25rem 1.5rem;
}
</style>
