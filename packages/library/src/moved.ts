/*
 * Brani spostati: quando la libreria passa in un'altra cartella (es. dal PC a
 * un NAS) i file nel nuovo percorso sembrano brani nuovi, e BPM, tonalità,
 * punteggio qualità, preferiti e posto nelle playlist resterebbero sul vecchio
 * record. Qui un brano nuovo della libreria riprende il record di un brano che
 * non c'è più dove era, se ha lo stesso nome di file e la stessa dimensione.
 */
import { basename } from "path";
import type { PlaylistRecord, TrackRecord } from "./db.js";

// come isInsideFolder di scanner.ts (che usa questo modulo: niente import circolare)
function isInsideFolder(path: string, folder: string): boolean {
	const norm = (p: string) =>
		p
			.replace(/[\\/]+/g, "/")
			.replace(/\/$/, "")
			.toLowerCase();
	const f = norm(folder);
	const p = norm(path);
	return p === f || p.startsWith(f + "/");
}

export interface MovedResult {
	/** brani che hanno ripreso i dati di quello vecchio */
	adopted: number;
	/** id dei record vecchi, da togliere dal database */
	removeIds: number[];
}

const movedKey = (t: TrackRecord) =>
	`${(t.filename || basename(t.path)).toLowerCase()}|${t.size}`;

/**
 * `tracks` e `playlists` vengono modificati qui. `exists` dice se il file di un
 * record vecchio c'è ancora (se sì, non è stato spostato: è una copia).
 */
export async function adoptMovedTracks(
	library: string,
	tracks: TrackRecord[],
	playlists: PlaylistRecord[],
	exists: (path: string) => Promise<boolean>
): Promise<MovedResult> {
	const res: MovedResult = { adopted: 0, removeIds: [] };

	// possibili vecchi: fuori dalla libreria attuale, o dentro ma non più trovati
	const old = new Map<string, TrackRecord[]>();
	for (const t of tracks) {
		if (isInsideFolder(t.path, library) && !t.missing) continue;
		const k = movedKey(t);
		const list = old.get(k);
		if (list) list.push(t);
		else old.set(k, [t]);
	}
	if (!old.size) return res;

	const used = new Set<number>();
	for (const t of tracks) {
		if (t.missing || !isInsideFolder(t.path, library)) continue;
		const candidates = old.get(movedKey(t));
		if (!candidates) continue;
		let prev: TrackRecord | undefined;
		for (const c of candidates) {
			if (used.has(c.id) || c.path === t.path) continue;
			if (await exists(c.path)) continue;
			prev = c;
			break;
		}
		if (!prev) continue;
		used.add(prev.id);

		// dati salvati dall'app: si tengono quelli già presenti sul brano nuovo
		if (t.analysis_version == null && prev.analysis_version != null) {
			t.bpm_detected = prev.bpm_detected;
			t.key_detected = prev.key_detected;
			t.analysis_version = prev.analysis_version;
			t.analysis_at = prev.analysis_at;
		}
		if (t.quality_version == null && prev.quality_version != null) {
			t.quality_score = prev.quality_score;
			t.quality_verdict = prev.quality_verdict;
			t.quality_version = prev.quality_version;
			t.quality_at = prev.quality_at;
		}
		if (t.favorite_changed_at == null && !t.favorite && prev.favorite) {
			t.favorite = prev.favorite;
			t.favorite_at = prev.favorite_at;
			t.favorite_changed_at = prev.favorite_changed_at ?? prev.favorite_at;
		}
		// in libreria da quando c'era il vecchio
		if (prev.added_at && prev.added_at < t.added_at) t.added_at = prev.added_at;

		const now = Date.now() / 1000;
		for (const pl of playlists) {
			if (!pl.paths.includes(prev.path)) continue;
			pl.paths = [
				...new Set(pl.paths.map((p) => (p === prev!.path ? t.path : p))),
			];
			pl.updated_at = now;
		}
		res.removeIds.push(prev.id);
		res.adopted++;
	}
	return res;
}
