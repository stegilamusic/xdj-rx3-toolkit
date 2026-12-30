// Funzioni e tipi condivisi dalle viste della Libreria (elenco, album, artista, playlist, player).
import { reactive } from "vue";

export interface LibTrack {
	id?: number;
	path: string;
	filename: string;
	extension: string;
	folder?: string;
	size: number;
	title?: string;
	artist?: string;
	album?: string;
	genre?: string;
	year?: number;
	isrc?: string;
	duration?: number;
	bitrate?: number;
	sample_rate?: number;
	bits?: number;
	channels?: number;
	codec?: string;
	lossless?: number;
	bpm?: number;
	musical_key?: string;
	bpm_source?: "tag" | "analysis";
	key_source?: "tag" | "analysis";
	analysis_version?: number;
	quality_version?: number;
	quality_score?: number;
	quality_verdict?: string;
	cover_id?: string;
	added_at?: number;
	// calcolati lato client
	_search: string;
	_camelot: string;
}

// ---------- utilità ----------

export function readStorage(key: string): string | null {
	try {
		return localStorage.getItem(key);
	} catch {
		return null;
	}
}
export function writeStorage(key: string, value: string) {
	try {
		localStorage.setItem(key, value);
	} catch {
		// ignorato
	}
}

/** Gli oggetti reattivi di Vue non passano dal contextBridge: li serializziamo. */
export function plain<T>(v: T): T {
	return JSON.parse(JSON.stringify(v));
}

/** Copia del brano senza i campi calcolati lato client. */
export function toRawTrack(track: LibTrack) {
	const copy: Partial<LibTrack> = { ...track };
	delete copy._search;
	delete copy._camelot;
	return copy;
}

export function formatSize(bytes?: number): string {
	if (!bytes) return "—";
	const k = 1024;
	const sizes = ["B", "KB", "MB", "GB", "TB"];
	const i = Math.floor(Math.log(bytes) / Math.log(k));
	return (bytes / Math.pow(k, i)).toFixed(i >= 3 ? 2 : 1) + " " + sizes[i];
}

export function formatDuration(sec?: number): string {
	if (!sec) return "—";
	const s = Math.round(sec);
	return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
}

export function formatBpm(bpm?: number): string {
	if (!bpm) return "—";
	return Number.isInteger(bpm) ? String(bpm) : bpm.toFixed(1);
}

export function scoreColor(score: number) {
	return score >= 85
		? "#22c55e"
		: score >= 70
			? "#84cc16"
			: score >= 55
				? "#eab308"
				: score >= 35
					? "#f97316"
					: "#ef4444";
}

// ---------- tonalità (notazione musicale + Camelot) ----------
// 8A = La minore, 8B = Do maggiore. Numeri vicini o stessa cifra = tonalità compatibili.

export const CAMELOT_MAJOR: Record<string, string> = {
	B: "1B",
	"F#": "2B",
	Gb: "2B",
	Db: "3B",
	"C#": "3B",
	Ab: "4B",
	"G#": "4B",
	Eb: "5B",
	"D#": "5B",
	Bb: "6B",
	"A#": "6B",
	F: "7B",
	C: "8B",
	G: "9B",
	D: "10B",
	A: "11B",
	E: "12B",
};
export const CAMELOT_MINOR: Record<string, string> = {
	"G#": "1A",
	Ab: "1A",
	"D#": "2A",
	Eb: "2A",
	"A#": "3A",
	Bb: "3A",
	F: "4A",
	C: "5A",
	G: "6A",
	D: "7A",
	A: "8A",
	E: "9A",
	B: "10A",
	"F#": "11A",
	Gb: "11A",
	"C#": "12A",
	Db: "12A",
};
export const MUSICAL_NAME: Record<string, string> = {
	"1A": "Abm",
	"2A": "Ebm",
	"3A": "Bbm",
	"4A": "Fm",
	"5A": "Cm",
	"6A": "Gm",
	"7A": "Dm",
	"8A": "Am",
	"9A": "Em",
	"10A": "Bm",
	"11A": "F#m",
	"12A": "Dbm",
	"1B": "B",
	"2B": "F#",
	"3B": "Db",
	"4B": "Ab",
	"5B": "Eb",
	"6B": "Bb",
	"7B": "F",
	"8B": "C",
	"9B": "G",
	"10B": "D",
	"11B": "A",
	"12B": "E",
};

export function toCamelot(key?: string): string {
	if (!key) return "";
	const k = key.trim();
	const cam = k.match(/^(\d{1,2})\s*([AB])$/i);
	if (cam) return `${Number(cam[1])}${cam[2].toUpperCase()}`;
	const m = k.match(
		/^([A-Ga-g])\s*([#b♯♭]?)\s*(m|min|minor|moll|maj|major|dur)?$/
	);
	if (!m) return "";
	const note = m[1].toUpperCase() + m[2].replace("♯", "#").replace("♭", "b");
	const minor = !!m[3] && /^m(in|inor|oll)?$/i.test(m[3]);
	return (minor ? CAMELOT_MINOR[note] : CAMELOT_MAJOR[note]) || "";
}

export function camelotOrder(c: string): number {
	const m = c.match(/^(\d{1,2})([AB])$/);
	return m ? Number(m[1]) * 2 + (m[2] === "B" ? 1 : 0) : 999;
}

/** Tonalità in notazione musicale ("C", "Am"), mai il codice Camelot. */
export function keyName(camelot?: string, fallback = ""): string {
	return (camelot && MUSICAL_NAME[camelot]) || fallback;
}

/** "Am" (o il tag originale se non riconosciuto). */
export function keyLabel(track: LibTrack): string {
	return keyName(track._camelot, track.musical_key || "");
}

/**
 * Tinta della ruota Camelot (come nei programmi DJ): 1 acquamarina, 3 lime,
 * 4 sabbia, 5 pesca, 7 rosa, 9 viola, 10 lavanda, 12 ciano
 */
const CAMELOT_HUE = [0, 165, 145, 100, 45, 20, 0, 335, 305, 275, 230, 205, 182];

/**
 * Colore della ruota Camelot: stesso numero = stesso colore. Tinte tenui
 * con testo scuro; le minori (A) più chiare delle maggiori (B).
 */
export function keyStyle(camelot: string): Record<string, string> {
	const m = camelot.match(/^(\d{1,2})([AB])$/);
	if (!m) return {};
	const hue = CAMELOT_HUE[Number(m[1])] ?? 0;
	return {
		backgroundColor: `hsl(${hue}, 72%, ${m[2] === "A" ? 79 : 64}%)`,
		color: "#151515",
	};
}

export function compatibleKeys(camelot: string): Set<string> {
	const m = camelot.match(/^(\d{1,2})([AB])$/);
	if (!m) return new Set([camelot]);
	const n = Number(m[1]);
	const l = m[2];
	const wrap = (x: number) => ((x + 11) % 12) + 1;
	return new Set([
		camelot,
		`${wrap(n - 1)}${l}`,
		`${wrap(n + 1)}${l}`,
		`${n}${l === "A" ? "B" : "A"}`,
	]);
}

// ---------- copertine e audio ----------
// Copertine dal protocollo rx3-cover://, audio da rx3-audio:// (entrambi registrati da Electron).

export const coverFallback = reactive<Record<string, string | null>>({});

export function coverSrc(track: LibTrack): string | null {
	const id = track.cover_id;
	if (!id) return null;
	if (id in coverFallback) return coverFallback[id];
	return `rx3-cover://covers/${id}`;
}

export async function onCoverError(track: LibTrack) {
	const id = track.cover_id;
	if (!id) return;
	if (id in coverFallback) {
		coverFallback[id] = null;
		return;
	}
	coverFallback[id] = null;
	try {
		const dataUrl: string | null = await window.api?.invoke(
			"library:getCover",
			id
		);
		if (dataUrl) coverFallback[id] = dataUrl;
	} catch {
		// segnaposto
	}
}

export function trackNumber(tr: LibTrack): number {
	const n = parseInt(tr.filename, 10);
	return Number.isFinite(n) ? n : 9999;
}

export function primaryArtist(artist?: string): string {
	return (artist || "").split(/,|&| feat\.? | ft\.? /i)[0].trim();
}

/** Colore dell'header di una pagina, stabile per lo stesso nome. */
export function heroColor(seed?: string): string {
	let h = 0;
	for (const ch of seed || "") h = (h * 31 + ch.charCodeAt(0)) >>> 0;
	return `hsl(${h % 360} 50% 26%)`;
}

/** Dimensione del titolo "hero": i titoli corti sono enormi e quelli lunghi si riducono. */
export function heroTitleSize(title?: string): string {
	const n = (title || "").length;
	if (n <= 14) return "clamp(3rem, 6.5vw, 6rem)";
	if (n <= 24) return "clamp(2.5rem, 5vw, 4.5rem)";
	if (n <= 40) return "clamp(2rem, 3.6vw, 3.25rem)";
	return "clamp(1.75rem, 2.6vw, 2.5rem)";
}

export function formatLongDuration(sec: number): string {
	const m = Math.round(sec / 60);
	return m >= 60 ? `${Math.floor(m / 60)} h ${m % 60} min` : `${m} min`;
}

/** Artisti di un brano: "A, B & C feat. D" -> ["A", "B", "C", "D"] */
export function splitArtists(artist?: string): string[] {
	return (
		(artist || "")
			// nomi corti con la barra (AC/DC) non sono due artisti
			.replace(/\b(\w{1,3})\/(\w{1,3})\b/g, "$1\u2215$2")
			.split(
				/\s*(?:,|&|\/|;| x | feat\.? | ft\.? | featuring | vs\.? | with )\s*/i
			)
			.map((a) => a.trim().replace(/\u2215/g, "/"))
			.filter(Boolean)
	);
}

export const NO_ALBUM = "__none__";

/** Chiave dell'album di un brano (nome + cartella: due edizioni in cartelle diverse restano separate). */
export function albumKeyOf(tr: { album?: string; folder?: string }): string {
	return tr.album?.trim()
		? `${tr.album.trim().toLowerCase()}|${(tr.folder || "").toLowerCase()}`
		: NO_ALBUM;
}

// ---------- tag NEW ----------
// Nuovo = aggiunto negli ultimi 7 giorni, esclusi i brani della prima scansione della libreria.
const NEW_DAYS = 7;
let libraryStart = 0;
export function setLibraryStart(tracks: { added_at?: number }[]) {
	libraryStart = Math.min(...tracks.map((t) => t.added_at || Infinity));
	if (!Number.isFinite(libraryStart)) libraryStart = 0;
}
export function isNew(tr: { added_at?: number }): boolean {
	if (!tr.added_at || !libraryStart) return false;
	const now = Date.now() / 1000;
	return (
		tr.added_at - libraryStart > 3600 && now - tr.added_at < NEW_DAYS * 86400
	);
}
