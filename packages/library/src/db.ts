import { randomUUID } from "crypto";

export interface TrackRecord {
	id: number;
	path: string;
	folder: string;
	filename: string;
	ext: string;
	size: number;
	mtime: number;
	title: string;
	artist: string;
	album: string;
	genre: string;
	year?: number;
	isrc: string;
	duration?: number;
	bitrate?: number;
	sample_rate?: number;
	channels?: number;
	bits?: number;
	codec: string;
	lossless: number;
	bpm?: number;
	musical_key?: string;
	camelot?: string;
	quality?: number;
	quality_label?: string;
	added_at: number;
	missing: number;
	has_cover: number;
	cover_path?: string;
	cover_id?: string;
	/** versione dello scanner che ha letto il file: se cambia, il file viene riletto */
	scan_version?: number;
	/** BPM e tonalità rilevati dall'analisi audio (usati quando mancano nei tag) */
	bpm_detected?: number;
	key_detected?: string;
	analysis_version?: number;
	/** punteggio Can I Mix It? (0–100) e relativo giudizio */
	quality_score?: number;
	quality_verdict?: string;
	quality_version?: number;
	/** preferito (cuore) e data in cui è stato aggiunto ai preferiti */
	favorite?: number;
	favorite_at?: number;
	/**
	 * Quando sono cambiati analisi, punteggio qualità e preferito: servono per
	 * unire questi dati con quelli degli altri PC che usano la stessa cartella
	 * (vince il più recente, vedi shared.ts).
	 */
	analysis_at?: number;
	quality_at?: number;
	favorite_changed_at?: number;
}

export interface PlaylistRecord {
	id: number;
	name: string;
	/** percorsi dei brani, nell'ordine della playlist */
	paths: string[];
	created_at: number;
	updated_at: number;
	/** ultima esportazione: cartella e nomi dei file creati (per poter togliere quelli rimossi) */
	exported?: { folder: string; files: string[]; at: number };
	/** copertina personalizzata scelta dall'utente (id nella cartella covers, come per i brani) */
	cover_id?: string;
	/** identificativo uguale su tutti i PC che condividono la cartella della libreria */
	uid?: string;
}

/** Playlist eliminata: serve per eliminarla anche sugli altri PC. */
export interface PlaylistTombstone {
	uid: string;
	at: number;
}

interface LibraryDbData {
	tracks: TrackRecord[];
	nextId: number;
	playlists?: PlaylistRecord[];
	nextPlaylistId?: number;
	deletedPlaylists?: PlaylistTombstone[];
	settings?: {
		playlistFolder?: string;
		/** chiave API LALAL.AI (account Pro) usata per separare gli stems */
		lalalApiKey?: string;
		/** con che cosa si separano gli stems: questo computer (se manca) o LALAL.AI */
		stemsEngine?: "lalal" | "local";
		/** cartella locale dove vengono salvati gli stems separati (flac/wav) */
		stemsFolder?: string;
		/** ultima chiavetta USB della console usata (ricontrollata a ogni apertura della pagina USB) */
		usbPath?: string;
		/** cartella locale dove vengono salvati i pacchetti .rx3stem pronti per la USB */
		rx3StemsFolder?: string;
		/** cartella dove l'app LALAL.AI scarica gli stems, da cui importarli nella cartella Stems */
		lalalImportFolder?: string;
		/** "on" da quando l'utente ha aperto la cartella Missing Stems */
		missingStemsFolder?: string;
		/** cartella della musica scelta dall'utente */
		libraryFolder?: string;
	};
}

export class LibraryDb {
	private path: string;
	private data: LibraryDbData;
	private dirty = false;
	private saveTimer?: NodeJS.Timeout;

	constructor(path: string) {
		this.path = path;
		this.data = { tracks: [], nextId: 1 };
	}

	async load(): Promise<void> {
		try {
			const { readFile } = await import("fs/promises");
			const raw = await readFile(this.path, "utf-8");
			this.data = JSON.parse(raw);
			this.data.playlists ??= [];
			this.data.nextPlaylistId ??= 1;
			this.data.settings ??= {};
		} catch {
			this.data = { tracks: [], nextId: 1 };
		}
	}

	async save(): Promise<void> {
		const { mkdir, writeFile } = await import("fs/promises");
		const { dirname } = await import("path");
		await mkdir(dirname(this.path), { recursive: true });
		await writeFile(this.path, JSON.stringify(this.data, null, 2));
		this.dirty = false;
	}

	async upsert(
		track: Partial<TrackRecord> & { path: string }
	): Promise<number> {
		const existing = this.data.tracks.find((t) => t.path === track.path);
		const now = Date.now() / 1000;

		if (existing) {
			// added_at resta quello della prima scansione
			const rest = { ...track };
			delete rest.added_at;
			Object.assign(existing, rest, { missing: 0 });
			this.dirty = true;
			return existing.id;
		}

		const id = this.data.nextId++;
		const record: TrackRecord = {
			id,
			path: track.path,
			folder: track.folder || "",
			filename: track.filename || "",
			ext: track.ext || "",
			size: track.size || 0,
			mtime: track.mtime || 0,
			title: track.title || "",
			artist: track.artist || "",
			album: track.album || "",
			genre: track.genre || "",
			year: track.year,
			isrc: track.isrc || "",
			duration: track.duration,
			bitrate: track.bitrate,
			sample_rate: track.sample_rate,
			channels: track.channels,
			bits: track.bits,
			codec: track.codec || "",
			lossless: track.lossless ?? 0,
			bpm: track.bpm,
			musical_key: track.musical_key,
			camelot: track.camelot,
			added_at: track.added_at ?? now,
			missing: 0,
			has_cover: track.has_cover ?? 0,
			cover_path: track.cover_path,
			cover_id: track.cover_id,
			scan_version: track.scan_version,
		};
		this.data.tracks.push(record);
		this.dirty = true;
		return id;
	}

	getAllTracks(): TrackRecord[] {
		return this.data.tracks.filter((t) => !t.missing);
	}

	getTrackByPath(path: string): TrackRecord | undefined {
		return this.data.tracks.find((t) => t.path === path);
	}

	/**
	 * Toglie un brano dalla libreria (il file va nel cestino a parte): sparisce dalle
	 * playlist, mentre il record resta come "mancante" così, se il file torna, BPM,
	 * tonalità e preferiti analizzati non vanno persi.
	 */
	removeTrack(path: string): boolean {
		const t = this.getTrackByPath(path);
		if (!t) return false;
		t.missing = 1;
		for (const pl of this.data.playlists ?? [])
			if (pl.paths.includes(path)) {
				pl.paths = pl.paths.filter((p) => p !== path);
				pl.updated_at = Date.now() / 1000;
			}
		this.touch();
		return true;
	}

	setFavorite(path: string, favorite: boolean): boolean {
		const t = this.getTrackByPath(path);
		if (!t) return false;
		const now = Date.now() / 1000;
		t.favorite = favorite ? 1 : 0;
		t.favorite_at = favorite ? now : undefined;
		t.favorite_changed_at = now;
		this.touch();
		return true;
	}

	// ---------- playlist ----------

	listPlaylists(): PlaylistRecord[] {
		return this.data.playlists ?? [];
	}

	getPlaylist(id: number): PlaylistRecord | undefined {
		return this.listPlaylists().find((p) => p.id === id);
	}

	createPlaylist(name: string, paths: string[] = []): PlaylistRecord {
		this.data.playlists ??= [];
		this.data.nextPlaylistId ??= 1;
		const now = Date.now() / 1000;
		const pl: PlaylistRecord = {
			id: this.data.nextPlaylistId++,
			name: name.trim() || "Playlist",
			paths: [...new Set(paths)],
			created_at: now,
			updated_at: now,
			uid: newUid(),
		};
		this.data.playlists.push(pl);
		this.touch();
		return pl;
	}

	updatePlaylist(
		id: number,
		patch: Partial<
			Pick<PlaylistRecord, "name" | "paths" | "exported" | "cover_id">
		>
	): PlaylistRecord | undefined {
		const pl = this.getPlaylist(id);
		if (!pl) return undefined;
		if (patch.name !== undefined) pl.name = patch.name.trim() || pl.name;
		if (patch.paths !== undefined) pl.paths = [...new Set(patch.paths)];
		if (patch.exported !== undefined) pl.exported = patch.exported;
		if (patch.cover_id !== undefined) pl.cover_id = patch.cover_id || undefined;
		// l'esportazione riguarda solo questo PC: non conta come modifica della playlist
		if (
			patch.name !== undefined ||
			patch.paths !== undefined ||
			patch.cover_id !== undefined
		)
			pl.updated_at = Date.now() / 1000;
		this.touch();
		return pl;
	}

	deletePlaylist(id: number): boolean {
		const pl = this.getPlaylist(id);
		if (!pl) return false;
		this.data.playlists = this.listPlaylists().filter((p) => p.id !== id);
		if (pl.uid) {
			this.data.deletedPlaylists ??= [];
			this.data.deletedPlaylists.push({ uid: pl.uid, at: Date.now() / 1000 });
		}
		this.touch();
		return true;
	}

	// ---------- condivisione con gli altri PC (vedi shared.ts) ----------

	/** Tutti i brani, anche quelli mancanti. */
	allTrackRecords(): TrackRecord[] {
		return this.data.tracks;
	}

	/** Le playlist così come sono salvate: modificabili da mergeShared. */
	playlistRecords(): PlaylistRecord[] {
		this.data.playlists ??= [];
		return this.data.playlists;
	}

	playlistTombstones(): PlaylistTombstone[] {
		this.data.deletedPlaylists ??= [];
		return this.data.deletedPlaylists;
	}

	newPlaylistId(): number {
		this.data.nextPlaylistId ??= 1;
		return this.data.nextPlaylistId++;
	}

	/** Toglie dei record dal database (es. quelli di brani spostati, ripresi da quelli nuovi). */
	removeTrackRecords(ids: number[]) {
		if (!ids.length) return;
		const drop = new Set(ids);
		this.data.tracks = this.data.tracks.filter((t) => !drop.has(t.id));
		this.touch();
	}

	/** Dati cambiati da fuori (es. uniti con gli altri PC): da salvare. */
	markChanged() {
		this.touch();
	}

	getSetting<K extends keyof NonNullable<LibraryDbData["settings"]>>(key: K) {
		return this.data.settings?.[key];
	}

	setSetting<K extends keyof NonNullable<LibraryDbData["settings"]>>(
		key: K,
		value: NonNullable<LibraryDbData["settings"]>[K]
	) {
		this.data.settings ??= {};
		this.data.settings[key] = value;
		this.touch();
	}

	private touch() {
		this.dirty = true;
		this.saveSoon(500);
	}

	getTrackById(id: number): TrackRecord | undefined {
		return this.data.tracks.find((t) => t.id === id);
	}

	setQuality(
		path: string,
		result: { score: number; verdict: string; version: number }
	): boolean {
		const t = this.getTrackByPath(path);
		if (!t) return false;
		t.quality_score = result.score;
		t.quality_verdict = result.verdict;
		t.quality_version = result.version;
		t.quality_at = Date.now() / 1000;
		this.dirty = true;
		this.saveSoon();
		return true;
	}

	/** Salva il risultato dell'analisi audio. Lo scanner non tocca questi campi. */
	setAnalysis(
		path: string,
		result: { bpm?: number | null; key?: string | null; version: number }
	): boolean {
		const t = this.getTrackByPath(path);
		if (!t) return false;
		t.bpm_detected = result.bpm ?? undefined;
		t.key_detected = result.key ?? undefined;
		t.analysis_version = result.version;
		t.analysis_at = Date.now() / 1000;
		this.dirty = true;
		this.saveSoon();
		return true;
	}

	private saveSoonTimer?: NodeJS.Timeout;
	/** Salvataggio ritardato: raggruppa molte scritture ravvicinate in una sola. */
	saveSoon(delayMs = 3000) {
		if (this.saveSoonTimer) clearTimeout(this.saveSoonTimer);
		this.saveSoonTimer = setTimeout(() => {
			this.save().catch(() => {
				// verrà ritentato dal salvataggio automatico
			});
		}, delayMs);
	}

	/** Segna come mancanti i brani sotto `folder` che non sono stati trovati nell'ultima scansione. */
	markMissing(folder: string, seen: Set<string>): number {
		const norm = (p: string) =>
			p
				.replace(/[\\/]+/g, "/")
				.replace(/\/$/, "")
				.toLowerCase();
		const prefix = norm(folder) + "/";
		let n = 0;
		for (const t of this.data.tracks) {
			if (norm(t.path).startsWith(prefix) && !seen.has(t.path) && !t.missing) {
				t.missing = 1;
				n++;
			}
		}
		if (n) this.dirty = true;
		return n;
	}

	async autoSave(intervalMs = 30000): Promise<void> {
		if (this.saveTimer) clearInterval(this.saveTimer);
		this.saveTimer = setInterval(async () => {
			if (this.dirty) {
				try {
					await this.save();
				} catch {
					// ignorato
				}
			}
		}, intervalMs);
		return this.save();
	}

	async close(): Promise<void> {
		if (this.saveTimer) clearInterval(this.saveTimer);
		if (this.dirty) await this.save();
	}
}

/** Identificativo casuale (uguale su tutti i PC una volta condiviso). */
export function newUid(): string {
	return randomUUID();
}

let globalDb: LibraryDb | null = null;
let globalDbPath: string | null = null;

export async function openLibraryDb(path: string): Promise<LibraryDb> {
	if (globalDb && globalDbPath === path) return globalDb;
	const db = new LibraryDb(path);
	await db.load();
	await db.autoSave();
	globalDb = db;
	globalDbPath = path;
	return db;
}

export function getLibraryDb(): LibraryDb {
	if (!globalDb) throw new Error("Library DB not initialized");
	return globalDb;
}

export async function closeLibraryDb(): Promise<void> {
	if (globalDb) {
		await globalDb.close();
		globalDb = null;
		globalDbPath = null;
	}
}
