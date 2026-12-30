/*
 * Dati della libreria condivisi tra i PC che usano la stessa cartella (es. su
 * un NAS): BPM e tonalità analizzati, punteggio qualità, preferiti e playlist.
 *
 * Stanno in <libreria>/.rx3-toolkit/library.json. Ogni PC tiene anche la sua
 * copia completa nel proprio database: a ogni sincronizzazione le due si
 * uniscono e, per ogni dato, vince la modifica più recente. Se due PC scrivono
 * il file nello stesso momento e uno dei due perde, alla sincronizzazione
 * successiva i suoi dati (ancora nel suo database) rientrano da soli.
 *
 * I brani sono indicati con il percorso dentro la cartella della libreria, così
 * vanno bene anche se un PC la vede come Z:\Library e un altro come
 * \\NAS\Musica\Library. Questo modulo non legge né scrive file: lo fa chi lo usa.
 */
import { isAbsolute, join, relative } from "path";
import type { PlaylistRecord, PlaylistTombstone, TrackRecord } from "./db.js";

export const SHARED_DIR = ".rx3-toolkit";
export const SHARED_FILE = "library.json";
/** copertine personalizzate delle playlist, con lo stesso nome (sha1) che hanno in locale */
export const SHARED_COVERS_DIR = "covers";

export interface SharedTrack {
	/** dimensione del file quando sono stati salvati i dati: se cambia, analisi e qualità non valgono più */
	size: number;
	/** analisi BPM/tonalità */
	a?: { bpm?: number; key?: string; v: number; at: number };
	/** punteggio Can I Mix It? */
	q?: { score: number; verdict: string; v: number; at: number };
	/** preferito */
	f?: { on: 0 | 1; since?: number; at: number };
}

export interface SharedPlaylist {
	name: string;
	/** percorsi dentro la libreria con "/"; assoluti per i brani fuori dalla libreria */
	tracks: string[];
	cover?: string;
	created: number;
	updated: number;
	/** eliminata (quando) */
	deleted?: number;
}

export interface SharedData {
	format: 1;
	tracks: Record<string, SharedTrack>;
	playlists: Record<string, SharedPlaylist>;
}

export function emptyShared(): SharedData {
	return { format: 1, tracks: {}, playlists: {} };
}

/** Legge il contenuto del file condiviso; null se non è un file valido (allora non va sovrascritto). */
export function parseShared(raw: string): SharedData | null {
	try {
		const d = JSON.parse(raw);
		if (!d || d.format !== 1 || typeof d.tracks !== "object") return null;
		d.playlists ??= {};
		return d as SharedData;
	} catch {
		return null;
	}
}

/** Percorso dentro la libreria ("Artista - Titolo.flac", "Sotto/cartella/x.mp3") o null se è fuori. */
export function relativeInLibrary(
	library: string,
	filePath: string
): string | null {
	const rel = relative(library, filePath);
	if (!rel || rel.startsWith("..") || isAbsolute(rel)) return null;
	return rel.replace(/\\/g, "/");
}

/** Chiave di un brano nel file condiviso: maiuscole/minuscole non contano (Windows, NAS). */
export function sharedKey(rel: string): string {
	return rel.toLowerCase();
}

/** Da percorso condiviso a percorso su questo PC. */
export function localPathFor(library: string, entry: string): string {
	if (
		isAbsolute(entry) ||
		/^[a-zA-Z]:[\\/]/.test(entry) ||
		entry.startsWith("\\\\")
	)
		return entry;
	return join(library, ...entry.split("/"));
}

export interface LocalLibrary {
	/** cartella della libreria su questo PC */
	library: string;
	/** tutti i brani del database (anche mancanti: non vengono toccati) */
	tracks: TrackRecord[];
	/** modificate qui dentro (aggiunte, cambiate, tolte) */
	playlists: PlaylistRecord[];
	tombstones: PlaylistTombstone[];
	newPlaylistId: () => number;
	newUid: () => string;
}

export interface MergeResult {
	/** il file condiviso va riscritto */
	sharedChanged: boolean;
	/** il database di questo PC è cambiato */
	localChanged: boolean;
	/** cosa è cambiato in locale, per aggiornare l'interfaccia */
	tracksChanged: boolean;
	playlistsChanged: boolean;
	/** copertine di playlist da copiare nella cartella condivisa */
	coversToShare: string[];
	/** copertine di playlist da prendere dalla cartella condivisa */
	coversToFetch: string[];
}

const same = (a: unknown, b: unknown) =>
	JSON.stringify(a) === JSON.stringify(b);

/** Unisce `shared` (modificato qui) con il database di questo PC (modificato qui). */
export function mergeShared(
	local: LocalLibrary,
	shared: SharedData
): MergeResult {
	const res: MergeResult = {
		sharedChanged: false,
		localChanged: false,
		tracksChanged: false,
		playlistsChanged: false,
		coversToShare: [],
		coversToFetch: [],
	};
	const localTrackChanged = () => {
		res.localChanged = true;
		res.tracksChanged = true;
	};

	// brani di questo PC dentro la libreria, per chiave
	const byKey = new Map<string, { track: TrackRecord; rel: string }>();
	for (const t of local.tracks) {
		if (t.missing) continue;
		const rel = relativeInLibrary(local.library, t.path);
		if (!rel) continue;
		byKey.set(sharedKey(rel), { track: t, rel });
	}

	// ---------- analisi, qualità, preferiti ----------
	for (const [key, { track: t }] of byKey) {
		let s = shared.tracks[key];
		if (!s) {
			s = shared.tracks[key] = { size: t.size };
			res.sharedChanged = true;
		} else if (s.size !== t.size) {
			// file cambiato: analisi e qualità salvate valgono per quello vecchio
			s.size = t.size;
			delete s.a;
			delete s.q;
			res.sharedChanged = true;
		}

		const la =
			t.analysis_version != null
				? {
						...(t.bpm_detected != null ? { bpm: t.bpm_detected } : {}),
						...(t.key_detected != null ? { key: t.key_detected } : {}),
						v: t.analysis_version,
						at: t.analysis_at ?? 0,
					}
				: undefined;
		if (s.a && (!la || s.a.at >= la.at)) {
			if (!same(s.a, la)) {
				t.bpm_detected = s.a.bpm;
				t.key_detected = s.a.key;
				t.analysis_version = s.a.v;
				t.analysis_at = s.a.at;
				localTrackChanged();
			}
		} else if (la) {
			s.a = la;
			res.sharedChanged = true;
		}

		const lq =
			t.quality_version != null && t.quality_score != null
				? {
						score: t.quality_score,
						verdict: t.quality_verdict ?? "",
						v: t.quality_version,
						at: t.quality_at ?? 0,
					}
				: undefined;
		if (s.q && (!lq || s.q.at >= lq.at)) {
			if (!same(s.q, lq)) {
				t.quality_score = s.q.score;
				t.quality_verdict = s.q.verdict;
				t.quality_version = s.q.v;
				t.quality_at = s.q.at;
				localTrackChanged();
			}
		} else if (lq) {
			s.q = lq;
			res.sharedChanged = true;
		}

		const lf =
			t.favorite != null || t.favorite_changed_at != null
				? {
						on: (t.favorite ? 1 : 0) as 0 | 1,
						...(t.favorite && t.favorite_at != null
							? { since: t.favorite_at }
							: {}),
						at: t.favorite_changed_at ?? t.favorite_at ?? 0,
					}
				: undefined;
		if (s.f && (!lf || s.f.at >= lf.at)) {
			if (!same(s.f, lf)) {
				t.favorite = s.f.on;
				t.favorite_at = s.f.on ? (s.f.since ?? s.f.at) : undefined;
				t.favorite_changed_at = s.f.at;
				localTrackChanged();
			}
		} else if (lf) {
			s.f = lf;
			res.sharedChanged = true;
		}
	}

	// ---------- playlist ----------
	const toShared = (p: string) => relativeInLibrary(local.library, p) ?? p;
	const toLocal = (entry: string) => {
		const hit = byKey.get(sharedKey(entry));
		return hit ? hit.track.path : localPathFor(local.library, entry);
	};

	for (const pl of local.playlists)
		if (!pl.uid) {
			pl.uid = local.newUid();
			res.localChanged = true;
		}

	const uids = new Set<string>([
		...Object.keys(shared.playlists),
		...local.playlists.map((p) => p.uid!),
		...local.tombstones.map((t) => t.uid),
	]);
	for (const uid of uids) {
		const L = local.playlists.find((p) => p.uid === uid);
		const T = local.tombstones.find((t) => t.uid === uid);
		const S = shared.playlists[uid];
		const localUpdated = L ? L.updated_at : T ? T.at : undefined;
		const localWins =
			localUpdated !== undefined && (!S || localUpdated > S.updated);

		if (localWins) {
			let next: SharedPlaylist;
			if (L) {
				next = {
					name: L.name,
					tracks: L.paths.map(toShared),
					...(L.cover_id ? { cover: L.cover_id } : {}),
					created: L.created_at,
					updated: L.updated_at,
				};
				if (L.cover_id) res.coversToShare.push(L.cover_id);
			} else {
				next = {
					name: S?.name ?? "",
					tracks: [],
					created: S?.created ?? T!.at,
					updated: T!.at,
					deleted: T!.at,
				};
			}
			if (!same(S, next)) {
				shared.playlists[uid] = next;
				res.sharedChanged = true;
			}
			continue;
		}
		if (!S) continue;

		if (S.deleted != null) {
			if (L) {
				local.playlists.splice(local.playlists.indexOf(L), 1);
				res.localChanged = res.playlistsChanged = true;
			}
			if (!T) {
				local.tombstones.push({ uid, at: S.updated });
				res.localChanged = true;
			}
			continue;
		}

		const paths = [...new Set(S.tracks.map(toLocal))];
		if (L) {
			const changed =
				L.name !== S.name ||
				!same(L.paths, paths) ||
				(L.cover_id ?? undefined) !== (S.cover ?? undefined) ||
				L.updated_at !== S.updated;
			if (changed) {
				L.name = S.name;
				L.paths = paths;
				L.cover_id = S.cover;
				L.created_at = S.created;
				L.updated_at = S.updated;
				res.localChanged = res.playlistsChanged = true;
			}
		} else {
			local.playlists.push({
				id: local.newPlaylistId(),
				uid,
				name: S.name,
				paths,
				created_at: S.created,
				updated_at: S.updated,
				...(S.cover ? { cover_id: S.cover } : {}),
			});
			res.localChanged = res.playlistsChanged = true;
		}
		if (S.cover) res.coversToFetch.push(S.cover);
		// una playlist ricreata con lo stesso uid non è più eliminata
		const ti = local.tombstones.findIndex((t) => t.uid === uid);
		if (ti >= 0) {
			local.tombstones.splice(ti, 1);
			res.localChanged = true;
		}
	}
	return res;
}
