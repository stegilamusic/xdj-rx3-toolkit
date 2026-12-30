// Mix della Home creati dalla Libreria: uno per ciascuno degli artisti con più brani.
// Cambiano ogni giorno (ordine casuale con il giorno come seme) ma restano uguali
// per tutta la giornata.
import { splitArtists } from "@/utils/library-common";
import { suggestTracks, type SuggestTrack } from "@/utils/playlist-suggest";

export interface MixTrack extends SuggestTrack {
	id?: number;
	filename: string;
	album?: string;
	folder?: string;
	cover_id?: string;
}

export interface HomeMix<T extends MixTrack = MixTrack> {
	key: string;
	/** testo della fascia sulla copertina, "Artista Mix" */
	label: string;
	/** artisti principali, per la riga sotto la copertina */
	artists: string[];
	/** id delle copertine (al massimo 4) per il mosaico */
	covers: string[];
	/** foto dell'artista, se l'utente ne ha scelta una */
	photo: string | null;
	tracks: T[];
}

const MIX_SIZE = 50;
const MIN_ARTIST_TRACKS = 3;

function hash(s: string): number {
	let h = 2166136261;
	for (let i = 0; i < s.length; i++) {
		h ^= s.charCodeAt(i);
		h = Math.imul(h, 16777619);
	}
	return h >>> 0;
}

/** generatore pseudo-casuale ripetibile (mulberry32) */
function rng(seed: number) {
	return () => {
		seed = (seed + 0x6d2b79f5) >>> 0;
		let t = seed;
		t = Math.imul(t ^ (t >>> 15), t | 1);
		t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
		return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
	};
}

function dailyShuffle<T>(list: T[], salt: string, day: string): T[] {
	const rand = rng(hash(`${day}|${salt}`));
	const a = [...list];
	for (let i = a.length - 1; i > 0; i--) {
		const j = Math.floor(rand() * (i + 1));
		[a[i], a[j]] = [a[j], a[i]];
	}
	return a;
}

function mainArtist(tr: MixTrack): string {
	return splitArtists(tr.artist)[0] || "";
}

/** artisti più presenti, con il nome come è scritto nei tag */
function topArtists(
	tracks: MixTrack[],
	limit: number,
	skip?: string
): string[] {
	const count = new Map<string, { name: string; n: number }>();
	for (const tr of tracks)
		for (const name of splitArtists(tr.artist)) {
			const k = name.toLowerCase();
			if (k === skip?.toLowerCase()) continue;
			const c = count.get(k) || { name, n: 0 };
			c.n++;
			count.set(k, c);
		}
	return [...count.values()]
		.sort((a, b) => b.n - a.n || a.name.localeCompare(b.name))
		.slice(0, limit)
		.map((c) => c.name);
}

function coversOf(tracks: MixTrack[], limit = 4): string[] {
	const seen = new Set<string>();
	const out: string[] = [];
	for (const tr of tracks) {
		if (!tr.cover_id || seen.has(tr.cover_id)) continue;
		seen.add(tr.cover_id);
		out.push(tr.cover_id);
		if (out.length >= limit) break;
	}
	return out;
}

export function today(): string {
	const d = new Date();
	return `${d.getFullYear()}-${d.getMonth() + 1}-${d.getDate()}`;
}

/**
 * Per gli artisti con più brani, i loro brani più quelli che
 * ci stanno bene accanto (BPM, tonalità, genere: lo stesso motore dei consigli).
 */
export function artistMixes<T extends MixTrack>(
	library: T[],
	photoOf: (artist: string) => string | null = () => null,
	limit = 8,
	day = today()
): HomeMix<T>[] {
	const playable = library.filter((tr) => tr.id);
	const byArtist = new Map<string, T[]>();
	for (const tr of playable) {
		const name = mainArtist(tr);
		if (!name) continue;
		const k = name.toLowerCase();
		const list = byArtist.get(k) || [];
		list.push(tr);
		byArtist.set(k, list);
	}
	return [...byArtist.values()]
		.filter((list) => list.length >= MIN_ARTIST_TRACKS)
		.sort((a, b) => b.length - a.length)
		.slice(0, limit)
		.map((own) => {
			const name = mainArtist(own[0]);
			const similar = suggestTracks(own, playable, {}, MIX_SIZE)
				.map((s) => s.track)
				.filter((tr) => mainArtist(tr).toLowerCase() !== name.toLowerCase());
			const ownPart = dailyShuffle(own, name, day).slice(0, 15);
			const rest = similar.slice(0, MIX_SIZE - ownPart.length);
			// alterna i brani dell'artista e quelli simili
			const tracks: T[] = [];
			for (let i = 0; tracks.length < ownPart.length + rest.length; i++) {
				if (ownPart[i]) tracks.push(ownPart[i]);
				if (rest[2 * i]) tracks.push(rest[2 * i]);
				if (rest[2 * i + 1]) tracks.push(rest[2 * i + 1]);
			}
			return {
				key: `artist-${name.toLowerCase()}`,
				label: `${name} Mix`,
				artists: [name, ...topArtists(rest, 2, name)],
				covers: coversOf(own, 1),
				photo: photoOf(name),
				tracks,
			};
		});
}
