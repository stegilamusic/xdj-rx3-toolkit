import { rename, stat, writeFile } from "fs/promises";
import { win32 } from "path";

/**
 * Esportazione delle playlist in formato rekordbox.xml.
 *
 * Rekordbox legge questo file da Preferenze > Avanzate > Database > rekordbox xml
 * (Libreria importata) e mostra le playlist nel nodo "rekordbox xml" della vista ad
 * albero, da cui si trascinano nella collezione. A differenza dell'.m3u8 porta con sé
 * anche BPM, tonalità e gli altri dati dei brani, e non tocca il database di Rekordbox.
 * Formato: "rekordbox xml format list" di Pioneer DJ / AlphaTheta.
 */

export interface RekordboxTrack {
	path: string;
	title?: string;
	artist?: string;
	album?: string;
	genre?: string;
	year?: number;
	/** secondi */
	duration?: number;
	/** kbps */
	bitrate?: number;
	sample_rate?: number;
	/** byte */
	size?: number;
	bpm?: number;
	/** tonalità in notazione musicale ("Am", "F#") o Camelot ("8A") */
	key?: string;
	/** secondi Unix */
	added_at?: number;
}

export interface RekordboxPlaylist {
	name: string;
	tracks: RekordboxTrack[];
}

export interface RekordboxExportResult {
	file: string;
	playlists: number;
	tracks: number;
	/** percorsi dei brani non trovati su disco (esclusi dal file) */
	missing: string[];
}

const KIND: Record<string, string> = {
	".mp3": "MP3 File",
	".wav": "WAV File",
	".aif": "AIFF File",
	".aiff": "AIFF File",
	".flac": "FLAC File",
	".m4a": "M4A File",
	".mp4": "M4A File",
	".aac": "M4A File",
};

const CAMELOT_TO_KEY: Record<string, string> = {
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

/** Ogni nota (anche enarmonica) verso il numero Camelot, per maggiore e minore. */
const MAJOR_TO_CAMELOT: Record<string, number> = {
	B: 1,
	"F#": 2,
	Gb: 2,
	Db: 3,
	"C#": 3,
	Ab: 4,
	"G#": 4,
	Eb: 5,
	"D#": 5,
	Bb: 6,
	"A#": 6,
	F: 7,
	C: 8,
	G: 9,
	D: 10,
	A: 11,
	E: 12,
};
const MINOR_TO_CAMELOT: Record<string, number> = {
	"G#": 1,
	Ab: 1,
	"D#": 2,
	Eb: 2,
	"A#": 3,
	Bb: 3,
	F: 4,
	C: 5,
	G: 6,
	D: 7,
	A: 8,
	E: 9,
	B: 10,
	"F#": 11,
	Gb: 11,
	"C#": 12,
	Db: 12,
};

/**
 * Tonalità nella notazione che usano Rekordbox e la Libreria dell'app
 * ("Am", "F#m", "Dbm", "Db"): ogni tonalità ha un solo nome, quindi "C#m" diventa "Dbm".
 * Accetta Camelot ("8A") e le varianti dei tag ("A minor", "Amin", "A♯m");
 * un valore non riconosciuto viene lasciato com'è.
 */
export function rekordboxTonality(key?: string): string {
	if (!key) return "";
	const k = key.trim();
	const cam = k.match(/^(\d{1,2})\s*([AB])$/i);
	if (cam)
		return CAMELOT_TO_KEY[`${Number(cam[1])}${cam[2].toUpperCase()}`] ?? k;
	const m = k.match(
		/^([A-Ga-g])\s*([#b♯♭]?)\s*(m|min|minor|moll|maj|major|dur)?$/i
	);
	if (!m) return k;
	const note = m[1].toUpperCase() + m[2].replace("♯", "#").replace("♭", "b");
	const minor = !!m[3] && /^m(in|inor|oll)?$/i.test(m[3]);
	const num = (minor ? MINOR_TO_CAMELOT : MAJOR_TO_CAMELOT)[note];
	return num ? CAMELOT_TO_KEY[`${num}${minor ? "A" : "B"}`] : k;
}

/**
 * Percorso del file nel formato di Rekordbox: file://localhost/C:/Musica/Brano%20uno.mp3
 * (separatori "/", ogni parte codificata come URL, la lettera di unità lasciata intatta).
 */
export function rekordboxLocation(path: string): string {
	const parts = path.replace(/\\/g, "/").split("/");
	const encoded = parts.map((part, i) =>
		i === 0 && /^[A-Za-z]:$/.test(part) ? part : encodeURIComponent(part)
	);
	const joined = encoded.join("/");
	return "file://localhost" + (joined.startsWith("/") ? "" : "/") + joined;
}

/** Testo valido in un attributo XML (escape e niente caratteri di controllo). */
function attr(value: string | number): string {
	return (
		String(value)
			// eslint-disable-next-line no-control-regex -- caratteri non ammessi in XML 1.0
			.replace(/[\u0000-\u0008\u000b\u000c\u000e-\u001f\ufffe\uffff]/g, "")
			.replace(/&/g, "&amp;")
			.replace(/</g, "&lt;")
			.replace(/>/g, "&gt;")
			.replace(/"/g, "&quot;")
			.replace(/'/g, "&apos;")
	);
}

function localDate(unixSeconds: number): string {
	const d = new Date(unixSeconds * 1000);
	const pad = (n: number) => String(n).padStart(2, "0");
	return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`;
}

/** Chiave per riconoscere lo stesso file in più playlist (Windows non distingue le maiuscole). */
function pathKey(path: string): string {
	return path.replace(/\\/g, "/").toLowerCase();
}

function trackElement(id: number, tr: RekordboxTrack): string {
	const ext = win32.extname(tr.path).toLowerCase();
	const attrs: [string, string | number | undefined][] = [
		["TrackID", id],
		// win32 riconosce le barre di Windows e quelle di Linux, su qualunque sistema giri l'app
		["Name", tr.title || win32.basename(tr.path, win32.extname(tr.path))],
		["Artist", tr.artist],
		["Album", tr.album],
		["Genre", tr.genre],
		["Kind", KIND[ext]],
		["Size", tr.size || undefined],
		["TotalTime", tr.duration ? Math.round(tr.duration) : undefined],
		["Year", tr.year || undefined],
		["AverageBpm", tr.bpm ? tr.bpm.toFixed(2) : undefined],
		["DateAdded", tr.added_at ? localDate(tr.added_at) : undefined],
		["BitRate", tr.bitrate ? Math.round(tr.bitrate) : undefined],
		["SampleRate", tr.sample_rate || undefined],
		["Tonality", rekordboxTonality(tr.key) || undefined],
		["Location", rekordboxLocation(tr.path)],
	];
	const body = attrs
		.filter(([, v]) => v !== undefined && v !== "")
		.map(([k, v]) => `${k}="${attr(v as string | number)}"`)
		.join(" ");
	return `    <TRACK ${body}/>`;
}

/**
 * Crea il testo di rekordbox.xml: una COLLECTION con ogni brano una sola volta
 * (anche se compare in più playlist) e un nodo per playlist sotto ROOT.
 */
export function buildRekordboxXml(
	playlists: RekordboxPlaylist[],
	product: { name: string; version: string } = {
		name: "RX3 Toolkit",
		version: "",
	}
): string {
	const ids = new Map<string, number>();
	const collection: string[] = [];
	const nodes: string[] = [];

	for (const pl of playlists) {
		const keys: number[] = [];
		for (const tr of pl.tracks) {
			const k = pathKey(tr.path);
			let id = ids.get(k);
			if (id === undefined) {
				id = ids.size + 1;
				ids.set(k, id);
				collection.push(trackElement(id, tr));
			}
			keys.push(id);
		}
		nodes.push(
			`      <NODE Name="${attr(pl.name)}" Type="1" KeyType="0" Entries="${keys.length}">`,
			...keys.map((id) => `        <TRACK Key="${id}"/>`),
			"      </NODE>"
		);
	}

	return [
		'<?xml version="1.0" encoding="UTF-8"?>',
		'<DJ_PLAYLISTS Version="1.0.0">',
		`  <PRODUCT Name="${attr(product.name)}" Version="${attr(product.version)}" Company=""/>`,
		`  <COLLECTION Entries="${collection.length}">`,
		...collection,
		"  </COLLECTION>",
		"  <PLAYLISTS>",
		`    <NODE Type="0" Name="ROOT" Count="${playlists.length}">`,
		...nodes,
		"    </NODE>",
		"  </PLAYLISTS>",
		"</DJ_PLAYLISTS>",
		"",
	].join("\r\n");
}

async function exists(path: string): Promise<boolean> {
	try {
		await stat(path);
		return true;
	} catch {
		return false;
	}
}

/**
 * Scrive tutte le playlist in `file` (di solito <cartella playlist>/rekordbox.xml).
 * I brani che non esistono più su disco vengono esclusi e riportati in `missing`.
 * Il file viene sostituito in un colpo solo, così Rekordbox non legge mai un file a metà.
 */
export async function exportRekordboxXml(
	playlists: RekordboxPlaylist[],
	file: string,
	product?: { name: string; version: string }
): Promise<RekordboxExportResult> {
	const missing = new Set<string>();
	const found = new Map<string, boolean>();
	const present: RekordboxPlaylist[] = [];

	for (const pl of playlists) {
		const tracks: RekordboxTrack[] = [];
		for (const tr of pl.tracks) {
			const k = pathKey(tr.path);
			if (!found.has(k)) found.set(k, await exists(tr.path));
			if (found.get(k)) tracks.push(tr);
			else missing.add(tr.path);
		}
		present.push({ name: pl.name, tracks });
	}

	const xml = buildRekordboxXml(present, product);
	const tmp = `${file}.tmp`;
	await writeFile(tmp, xml, "utf-8");
	await rename(tmp, file);

	return {
		file,
		playlists: present.length,
		tracks: [...found.values()].filter(Boolean).length,
		missing: [...missing],
	};
}
