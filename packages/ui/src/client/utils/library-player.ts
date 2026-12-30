// Player dei brani della libreria: un unico <audio> per tutta l'app, con coda (album o elenco filtrato).
// La barra in basso (LibraryPlayer.vue) mostra lo stato; le viste chiamano play()/toggle().

import { reactive } from "vue";

export interface PlayerTrack {
	id?: number;
	path: string;
	title?: string;
	filename: string;
	artist?: string;
	album?: string;
	folder?: string;
	year?: number;
	codec?: string;
	lossless?: number;
	bitrate?: number;
	musical_key?: string;
	cover_id?: string;
	duration?: number;
	bpm?: number;
	_camelot?: string;
}

const VOLUME_KEY = "rx3-player-volume";
const SHUFFLE_KEY = "rx3-player-shuffle";

function readShuffle(): boolean {
	try {
		return localStorage.getItem(SHUFFLE_KEY) === "1";
	} catch {
		return false;
	}
}

function shuffled<T>(list: T[]): T[] {
	const a = [...list];
	for (let i = a.length - 1; i > 0; i--) {
		const j = Math.floor(Math.random() * (i + 1));
		[a[i], a[j]] = [a[j], a[i]];
	}
	return a;
}

/** ordine originale della coda, per tornare indietro quando si spegne la riproduzione casuale */
let originalQueue: PlayerTrack[] = [];

function readVolume(): number {
	try {
		const v = Number(localStorage.getItem(VOLUME_KEY));
		return Number.isFinite(v) && v > 0 && v <= 1 ? v : 0.8;
	} catch {
		return 0.8;
	}
}

export const player = reactive({
	/** player a schermo intero aperto */
	full: false,
	/** pannello "In coda" aperto nel player a schermo intero */
	queueOpen: false,
	queue: [] as PlayerTrack[],
	index: -1,
	current: null as PlayerTrack | null,
	playing: false,
	time: 0,
	duration: 0,
	volume: readVolume(),
	muted: false,
	error: false,
	/** riproduzione casuale */
	shuffle: readShuffle(),
});

let audio: HTMLAudioElement | null = null;

function getAudio(): HTMLAudioElement {
	if (audio) return audio;
	audio = new Audio();
	audio.preload = "auto";
	audio.volume = player.volume;
	audio.addEventListener("play", () => (player.playing = true));
	audio.addEventListener("pause", () => (player.playing = false));
	audio.addEventListener(
		"timeupdate",
		() => (player.time = audio!.currentTime)
	);
	audio.addEventListener(
		"loadedmetadata",
		() => (player.duration = audio!.duration || player.current?.duration || 0)
	);
	audio.addEventListener("ended", () => next(true));
	audio.addEventListener("error", () => {
		player.error = true;
		player.playing = false;
	});
	return audio;
}

export function audioUrl(track: PlayerTrack): string {
	return track.id ? `rx3-audio://track/${track.id}` : "";
}

export function isCurrent(track: PlayerTrack): boolean {
	return !!player.current && player.current.path === track.path;
}

export function isPlaying(track: PlayerTrack): boolean {
	return isCurrent(track) && player.playing;
}

function load(index: number, autoplay = true) {
	const track = player.queue[index];
	if (!track || !track.id) return;
	const a = getAudio();
	player.index = index;
	player.current = track;
	player.time = 0;
	player.duration = track.duration || 0;
	player.error = false;
	a.src = audioUrl(track);
	if (autoplay) {
		a.play().catch(() => (player.playing = false));
	}
}

/** Riproduce `track`; `queue` è la lista da cui proseguire (album o elenco visibile). */
export function play(track: PlayerTrack, queue?: PlayerTrack[]) {
	if (isCurrent(track)) {
		toggle();
		return;
	}
	const q = (queue && queue.length ? queue : [track]).filter((t) => t.id);
	const i = q.findIndex((t) => t.path === track.path);
	originalQueue = i >= 0 ? q : [track];
	if (player.shuffle) {
		// il brano scelto per primo, poi il resto in ordine casuale
		player.queue = [
			track,
			...shuffled(originalQueue.filter((t) => t.path !== track.path)),
		];
		load(0);
	} else {
		player.queue = originalQueue;
		load(i >= 0 ? i : 0);
	}
}

/** Attiva/disattiva la riproduzione casuale: rimescola i brani dopo quello in riproduzione. */
export function toggleShuffle() {
	player.shuffle = !player.shuffle;
	try {
		localStorage.setItem(SHUFFLE_KEY, player.shuffle ? "1" : "0");
	} catch {
		// ignorato
	}
	const cur = player.current;
	if (!cur || !player.queue.length) return;
	if (player.shuffle) {
		originalQueue = [...player.queue];
		player.queue = [
			cur,
			...shuffled(player.queue.filter((t) => t.path !== cur.path)),
		];
		player.index = 0;
	} else {
		const base = originalQueue.length ? originalQueue : player.queue;
		// i brani aggiunti mentre era attiva restano in coda
		const extra = player.queue.filter(
			(t) => !base.some((b) => b.path === t.path)
		);
		player.queue = [...base, ...extra];
		player.index = Math.max(
			0,
			player.queue.findIndex((t) => t.path === cur.path)
		);
	}
}

export function toggle() {
	if (!player.current) return;
	const a = getAudio();
	if (a.paused) a.play().catch(() => {});
	else a.pause();
}

export function next(auto = false) {
	if (player.index + 1 < player.queue.length) load(player.index + 1);
	else if (auto) player.playing = false;
}

export function prev() {
	const a = getAudio();
	// come nei lettori classici: se il brano è avanzato, "indietro" riparte dall'inizio
	if (a.currentTime > 3 || player.index <= 0) a.currentTime = 0;
	else load(player.index - 1);
}

export function seek(seconds: number) {
	const a = getAudio();
	if (Number.isFinite(seconds))
		a.currentTime = Math.max(0, Math.min(seconds, player.duration || seconds));
}

export function setVolume(v: number) {
	player.volume = Math.max(0, Math.min(1, v));
	player.muted = player.volume === 0;
	getAudio().volume = player.volume;
	try {
		localStorage.setItem(VOLUME_KEY, String(player.volume || 0.8));
	} catch {
		// ignorato
	}
}

export function toggleMute() {
	const a = getAudio();
	player.muted = !player.muted;
	a.muted = player.muted;
}

/** Mette il brano subito dopo quello in riproduzione (o lo avvia se non suona nulla). */
export function playNext(track: PlayerTrack) {
	if (!player.current) return play(track);
	const q = player.queue.filter(
		(t) => t.path !== track.path || t.path === player.current!.path
	);
	const at = q.findIndex((t) => t.path === player.current!.path);
	q.splice(at + 1, 0, track);
	player.queue = q;
	player.index = at;
	// anche nell'ordine originale, per quando si spegne la riproduzione casuale
	const o = originalQueue.filter((t) => t.path !== track.path);
	const oi = o.findIndex((t) => t.path === player.current!.path);
	o.splice(oi + 1, 0, track);
	originalQueue = o;
}

/** Aggiunge il brano in fondo alla coda (o lo avvia se non suona nulla). */
export function addToQueue(track: PlayerTrack) {
	if (!player.current) return play(track);
	if (!player.queue.some((t) => t.path === track.path)) {
		player.queue = [...player.queue, track];
		originalQueue = [...originalQueue, track];
	}
}

/** Apre il player a schermo intero con la coda visibile. */
export function showQueue() {
	if (!player.current) return;
	player.full = true;
	player.queueOpen = true;
}

/** Salta a un brano della coda. */
export function playIndex(i: number) {
	if (i >= 0 && i < player.queue.length) load(i);
}

export function stop() {
	player.full = false;
	if (audio) {
		audio.pause();
		audio.removeAttribute("src");
		audio.load();
	}
	player.current = null;
	player.queue = [];
	originalQueue = [];
	player.index = -1;
	player.playing = false;
	player.time = 0;
}
