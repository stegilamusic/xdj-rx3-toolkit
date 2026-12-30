import { readdir, stat } from "fs/promises";
import { join, extname, dirname } from "path";
import { parseFile } from "music-metadata";
import type { LibraryTrack, LibraryStats } from "./types.js";
import { openLibraryDb } from "./db.js";

type LibraryDbInstance = Awaited<ReturnType<typeof openLibraryDb>>;
import { adoptMovedTracks } from "./moved.js";
import { saveCover, findFolderCover, clearFolderCoverCache } from "./covers.js";
import {
	resolveArtist,
	resolveTitle,
	parseFilename,
	formatLabel,
} from "./metadata.js";

const AUDIO_EXTENSIONS = new Set([
	".mp3",
	".flac",
	".m4a",
	".mp4",
	".wav",
	".aif",
	".aiff",
	".ogg",
	".opus",
	".aac",
	".wma",
]);
const LOSSLESS = new Set(["FLAC", "ALAC", "WAV", "AIFF"]);

/** Cartelle ignorate dalla scansione. */
export const IGNORED_FOLDERS = new Set([
	// dove finiscono i doppioni messi da parte (vedi set-aside.ts)
	"_duplicates",
	"$recycle.bin",
	"system volume information",
	// dati condivisi tra i PC (vedi shared.ts)
	".rx3-toolkit",
]);

/**
 * Incrementare quando cambia il modo in cui leggiamo i tag:
 * i file già in DB con una versione diversa vengono riletti alla prossima scansione.
 */
export const SCAN_VERSION = 2;

/**
 * La cartella della libreria non si raggiunge (disco di rete spento, rete
 * assente, unità scollegata): la scansione si ferma senza toccare il database,
 * così i brani non risultano spariti.
 */
/**
 * Il file di un vecchio record c'è ancora? Se la sua cartella non si raggiunge
 * (es. un disco di rete spento) si risponde di sì: meglio non spostare nulla.
 */
function movedSourceExists() {
	const folders = new Map<string, Promise<boolean>>();
	return async (path: string) => {
		const dir = dirname(path);
		let ok = folders.get(dir);
		if (!ok) folders.set(dir, (ok = isFolderReachable(dir, 3000)));
		if (!(await ok)) return true;
		return stat(path).then(
			() => true,
			() => false
		);
	};
}

export class LibraryFolderUnreachableError extends Error {
	readonly code = "LIBRARY_UNREACHABLE";
	constructor(readonly folder: string) {
		super(`LIBRARY_UNREACHABLE: ${folder}`);
		this.name = "LibraryFolderUnreachableError";
	}
}

/**
 * Vero se la cartella esiste e si può leggere. Su una cartella di rete
 * scollegata Windows può aspettare a lungo prima di rispondere: oltre
 * `timeoutMs` la si considera non raggiungibile.
 */
export async function isFolderReachable(
	folder: string,
	timeoutMs = 8000
): Promise<boolean> {
	if (!folder) return false;
	let timer: ReturnType<typeof setTimeout> | undefined;
	const timeout = new Promise<boolean>((resolve) => {
		timer = setTimeout(() => resolve(false), timeoutMs);
	});
	const check = readdir(folder).then(
		() => true,
		() => false
	);
	try {
		return await Promise.race([check, timeout]);
	} finally {
		clearTimeout(timer);
	}
}

function isAudioFile(filename: string): boolean {
	return AUDIO_EXTENSIONS.has(extname(filename).toLowerCase());
}

async function walk(dir: string, results: LibraryTrack[]): Promise<void> {
	let entries;
	try {
		entries = await readdir(dir, { withFileTypes: true });
	} catch {
		return;
	}

	for (const entry of entries) {
		const fullPath = join(dir, entry.name);
		if (entry.isDirectory()) {
			if (IGNORED_FOLDERS.has(entry.name.toLowerCase())) continue;
			await walk(fullPath, results);
		} else if (
			entry.isFile() &&
			isAudioFile(entry.name) &&
			!entry.name.startsWith("._")
		) {
			try {
				const st = await stat(fullPath);
				results.push({
					path: fullPath,
					filename: entry.name,
					extension: extname(entry.name).toLowerCase(),
					size: st.size,
					folder: dirname(fullPath),
				});
			} catch {
				// ignorato
			}
		}
	}
}

export interface ScanProgress {
	done: number;
	total: number;
}

interface ScanOptions {
	dbPath?: string;
	coversFolder?: string;
	/** rilegge tutti i file anche se non sono cambiati */
	force?: boolean;
	onProgress?: (p: ScanProgress) => void;
}

export async function scanLibrary(
	folder: string,
	options: ScanOptions = {}
): Promise<LibraryTrack[]> {
	if (!(await isFolderReachable(folder)))
		throw new LibraryFolderUnreachableError(folder);
	const results: LibraryTrack[] = [];
	await walk(folder, results);

	if (!options.dbPath) return results;

	const db = await openLibraryDb(options.dbPath);
	clearFolderCoverCache();
	const seen = new Set<string>();
	const total = results.length;
	let done = 0;
	let lastEmit = 0;

	for (const track of results) {
		seen.add(track.path);
		try {
			const st = await stat(track.path);
			const mtime = st.mtimeMs / 1000;
			const existing = db.getTrackByPath(track.path);

			// Scansione incrementale: file invariato e già letto con lo scanner attuale
			const coverOk = !existing?.has_cover || !!existing?.cover_id;
			if (
				!options.force &&
				existing &&
				existing.scan_version === SCAN_VERSION &&
				existing.size === st.size &&
				Math.abs(existing.mtime - mtime) < 1 &&
				coverOk
			) {
				await db.upsert({ path: track.path });
				continue;
			}

			const metadata = await parseFile(track.path);
			const common = metadata.common;
			const format = metadata.format;

			const codec = formatLabel(
				format.codec,
				format.container,
				track.extension
			);
			const pic = common.picture?.[0];

			let coverId: string | undefined;
			if (options.coversFolder) {
				if (pic?.data?.length) {
					coverId = await saveCover(pic.data, pic.format, options.coversFolder);
				} else {
					coverId =
						(await findFolderCover(track.folder!, options.coversFolder)) ??
						undefined;
				}
			}

			await db.upsert({
				path: track.path,
				folder: track.folder,
				filename: track.filename,
				ext: track.extension,
				size: st.size,
				mtime,
				title: resolveTitle(common, track.filename),
				artist: resolveArtist(common, track.filename),
				album: common.album?.trim() || "",
				genre: common.genre?.[0] ?? "",
				year: common.year || undefined,
				isrc: common.isrc?.[0] ?? "",
				duration: format.duration ? Math.round(format.duration) : undefined,
				bitrate: format.bitrate ? Math.round(format.bitrate / 1000) : undefined,
				sample_rate: format.sampleRate,
				channels: format.numberOfChannels,
				bits: format.bitsPerSample,
				codec,
				lossless: format.lossless || LOSSLESS.has(codec) ? 1 : 0,
				bpm: common.bpm ? Math.round(Number(common.bpm) * 10) / 10 : undefined,
				musical_key: common.key || undefined,
				has_cover: coverId ? 1 : 0,
				cover_id: coverId,
				cover_path: undefined,
				scan_version: SCAN_VERSION,
			});
		} catch {
			// tag illeggibili: valori minimi dal nome file
			const { artist, title } = parseFilename(track.filename);
			await db.upsert({
				path: track.path,
				folder: track.folder,
				filename: track.filename,
				ext: track.extension,
				size: track.size,
				mtime: 0,
				title,
				artist: artist ?? "",
				album: "",
				genre: "",
				isrc: "",
				codec: track.extension.replace(".", "").toUpperCase(),
				lossless: 0,
				has_cover: 0,
				scan_version: SCAN_VERSION,
			});
		} finally {
			done++;
			const now = Date.now();
			if (options.onProgress && (now - lastEmit > 250 || done === total)) {
				lastEmit = now;
				options.onProgress({ done, total });
			}
		}
	}

	// la cartella può scollegarsi a metà scansione: in quel caso i brani non
	// visti non sono spariti davvero e non vanno segnati come mancanti
	if (!(await isFolderReachable(folder))) {
		await db.save();
		throw new LibraryFolderUnreachableError(folder);
	}
	db.markMissing(folder, seen);
	// libreria spostata (es. dal PC al NAS): i brani riprendono i loro dati
	await adoptMovedInDb(db, folder);
	await db.save();
	return results;
}

async function adoptMovedInDb(db: LibraryDbInstance, folder: string) {
	const moved = await adoptMovedTracks(
		folder,
		db.allTrackRecords(),
		db.playlistRecords(),
		movedSourceExists()
	);
	db.removeTrackRecords(moved.removeIds);
	return moved.adopted;
}

/**
 * Senza scansione (es. all'avvio, prima che partano le analisi): i brani già
 * nella libreria riprendono i dati di quelli spostati. Restituisce quanti.
 */
export async function adoptMovedTracksInLibrary(
	dbPath: string,
	folder: string
): Promise<number> {
	if (!(await isFolderReachable(folder))) return 0;
	const db = await openLibraryDb(dbPath);
	const adopted = await adoptMovedInDb(db, folder);
	if (adopted) await db.save();
	return adopted;
}

/** Vero se `path` si trova dentro `folder` (confronto case-insensitive, separatori / e \\). */
export function isInsideFolder(path: string, folder: string): boolean {
	const norm = (p: string) =>
		p
			.replace(/[\\/]+/g, "/")
			.replace(/\/$/, "")
			.toLowerCase();
	const f = norm(folder);
	const p = norm(path);
	return p === f || p.startsWith(f + "/");
}

export async function getTracksFromDb(
	dbPath: string,
	folder?: string
): Promise<LibraryTrack[]> {
	const db = await openLibraryDb(dbPath);
	let records = db.getAllTracks();
	if (folder) records = records.filter((r) => isInsideFolder(r.path, folder));
	return records.map((r) => ({
		id: r.id,
		path: r.path,
		filename: r.filename,
		extension: r.ext,
		size: r.size,
		folder: r.folder,
		artist: r.artist,
		title: r.title,
		album: r.album,
		genre: r.genre,
		year: r.year,
		isrc: r.isrc,
		duration: r.duration,
		bitrate: r.bitrate,
		sample_rate: r.sample_rate,
		channels: r.channels,
		bits: r.bits,
		codec: r.codec,
		lossless: r.lossless,
		// i tag hanno la precedenza; se mancano si usa il valore rilevato dall'analisi
		bpm: r.bpm || r.bpm_detected,
		musical_key: r.musical_key || r.key_detected,
		bpm_source: r.bpm ? "tag" : r.bpm_detected ? "analysis" : undefined,
		key_source: r.musical_key ? "tag" : r.key_detected ? "analysis" : undefined,
		analysis_version: r.analysis_version,
		quality_score: r.quality_score,
		quality_verdict: r.quality_verdict,
		quality_version: r.quality_version,
		favorite: r.favorite,
		favorite_at: r.favorite_at,
		camelot: r.camelot,
		has_cover: r.has_cover,
		cover_id: r.cover_id,
		added_at: r.added_at,
	}));
}

export function getLibraryStats(tracks: LibraryTrack[]): LibraryStats {
	const byExtension: Record<string, number> = {};
	let totalSize = 0;

	for (const track of tracks) {
		byExtension[track.extension] = (byExtension[track.extension] || 0) + 1;
		totalSize += track.size;
	}

	return {
		total: tracks.length,
		byExtension,
		totalSize,
		duplicates: 0,
	};
}
