// Brani consigliati per una playlist: quelli della libreria che somigliano di più ai
// brani già dentro, per BPM, tonalità (ruota Camelot), genere, artisti e anno.
// Con la playlist vuota vengono prima i brani del genere scritto nel nome della
// playlist, se c'è, poi quelli aggiunti per ultimi.
import { compatibleKeys } from "./library-common";

export interface SuggestTrack {
	path: string;
	title?: string;
	artist?: string;
	genre?: string;
	year?: number;
	bpm?: number;
	_camelot?: string;
	added_at?: number;
}

export type SuggestReason = "bpm" | "key" | "genre" | "artist";

export interface Suggestion<T extends SuggestTrack> {
	track: T;
	score: number;
	/** perché è consigliato, dal motivo più forte al più debole */
	reasons: SuggestReason[];
}

export interface SuggestFilters {
	genre?: string | null;
	/** fascia di BPM [da, a): il brano è dentro se da <= bpm < a */
	bpm?: readonly [number, number] | null;
}

/** Fasce di BPM proposte come filtri. */
export const BPM_RANGES: readonly (readonly [number, number])[] = [
	[0, 95],
	[95, 110],
	[110, 120],
	[120, 130],
	[130, 145],
	[145, 1000],
];

const WEIGHTS = { bpm: 0.35, key: 0.25, genre: 0.25, artist: 0.1, year: 0.05 };
/** scarto di BPM oltre il quale due brani non si mixano più senza stonare (pitch ±6%) */
const BPM_WINDOW = 0.06;
/** brani dello stesso artista in cima ai consigli, prima che gli altri passino in fondo */
const MAX_PER_ARTIST = 2;

export function artistsOf(artist?: string): string[] {
	if (!artist) return [];
	return artist
		.split(/\s*(?:,|;|&|\/|\bfeat\b\.?|\bft\b\.?|\bx\b)\s*/i)
		.map((a) => a.trim().toLowerCase())
		.filter(Boolean);
}

function genreTokens(genre?: string): string[] {
	if (!genre) return [];
	return genre
		.split(/[/,;&]/)
		.map((g) => g.trim().toLowerCase())
		.filter(Boolean);
}

/** 1 = stesso BPM, 0 = troppo lontano. Il doppio o la metà del tempo valgono un po' meno. */
export function bpmSimilarity(a?: number, b?: number): number {
	if (!a || !b) return 0;
	let best = 0;
	for (const [f, weight] of [
		[1, 1],
		[2, 0.8],
		[0.5, 0.8],
	] as const) {
		const diff = Math.abs(a * f - b) / b;
		best = Math.max(best, weight * Math.max(0, 1 - diff / BPM_WINDOW));
	}
	return best;
}

/** 1 = stessa tonalità, 0.8 = compatibile sulla ruota Camelot, 0 = no. */
export function keySimilarity(a?: string, b?: string): number {
	if (!a || !b) return 0;
	if (a === b) return 1;
	return compatibleKeys(b).has(a) ? 0.8 : 0;
}

function genreSimilarity(a?: string, b?: string): number {
	if (!a || !b) return 0;
	if (a.toLowerCase() === b.toLowerCase()) return 1;
	const tb = new Set(genreTokens(b));
	return genreTokens(a).some((g) => tb.has(g)) ? 0.6 : 0;
}

export function matchesFilters(tr: SuggestTrack, f: SuggestFilters): boolean {
	if (f.genre && genreSimilarity(tr.genre, f.genre) < 1) return false;
	if (f.bpm) {
		if (!tr.bpm) return false;
		const [from, to] = f.bpm;
		if (tr.bpm < from || tr.bpm >= to) return false;
	}
	return true;
}

/** Genere della libreria contenuto nel nome della playlist ("Afro House 2026" -> "Afro House"). */
export function genreFromName(name: string, genres: string[]): string | null {
	const n = name.toLowerCase();
	let best: string | null = null;
	for (const g of genres)
		if (n.includes(g.toLowerCase()) && (!best || g.length > best.length))
			best = g;
	return best;
}

/** I generi più presenti nella libreria, dal più frequente. */
export function topGenres(tracks: SuggestTrack[], limit = 8): string[] {
	const count = new Map<string, number>();
	for (const tr of tracks)
		if (tr.genre) count.set(tr.genre, (count.get(tr.genre) || 0) + 1);
	return [...count.entries()]
		.sort((a, b) => b[1] - a[1] || a[0].localeCompare(b[0]))
		.slice(0, limit)
		.map(([g]) => g);
}

function average(values: number[]): number {
	return values.length ? values.reduce((s, v) => s + v, 0) / values.length : 0;
}

/**
 * Per BPM e tonalità conta soprattutto abbinarsi bene ad almeno un brano (gli si può
 * mettere accanto nel set), un po' anche alla playlist intera: così una playlist
 * varia non spegne i consigli.
 */
function blend(values: number[]): number {
	return values.length ? 0.7 * Math.max(...values) + 0.3 * average(values) : 0;
}

/**
 * Classifica i brani della libreria per somiglianza con quelli della playlist.
 * `seeds` sono i brani già nella playlist, `library` tutti i brani. `nameGenre` (il
 * genere nel nome della playlist) conta solo finché la playlist è vuota.
 */
export function suggestTracks<T extends SuggestTrack>(
	seeds: SuggestTrack[],
	library: T[],
	filters: SuggestFilters = {},
	limit = 50,
	nameGenre: string | null = null
): Suggestion<T>[] {
	const inside = new Set(seeds.map((s) => s.path));
	const candidates = library.filter(
		(tr) => !inside.has(tr.path) && matchesFilters(tr, filters)
	);

	const withBpm = seeds.filter((s) => s.bpm);
	const withKey = seeds.filter((s) => s._camelot);
	const withGenre = seeds.filter((s) => s.genre);
	const withYear = seeds.filter((s) => s.year);
	const seedArtists = new Set(seeds.flatMap((s) => artistsOf(s.artist)));

	// pesi solo per le caratteristiche che la playlist ha davvero
	const weights = {
		bpm: withBpm.length ? WEIGHTS.bpm : 0,
		key: withKey.length ? WEIGHTS.key : 0,
		genre: withGenre.length ? WEIGHTS.genre : 0,
		artist: seedArtists.size ? WEIGHTS.artist : 0,
		year: withYear.length ? WEIGHTS.year : 0,
	};
	const total = Object.values(weights).reduce((s, w) => s + w, 0);

	const scored: Suggestion<T>[] = candidates.map((tr) => {
		if (!total) {
			const g = nameGenre ? genreSimilarity(tr.genre, nameGenre) : 0;
			return { track: tr, score: g, reasons: g >= 1 ? ["genre"] : [] };
		}
		const parts = {
			bpm: blend(withBpm.map((s) => bpmSimilarity(tr.bpm, s.bpm))),
			key: blend(withKey.map((s) => keySimilarity(tr._camelot, s._camelot))),
			genre: average(withGenre.map((s) => genreSimilarity(tr.genre, s.genre))),
			artist: artistsOf(tr.artist).some((a) => seedArtists.has(a)) ? 1 : 0,
			year: average(
				withYear.map((s) =>
					tr.year ? Math.max(0, 1 - Math.abs(tr.year - s.year!) / 8) : 0
				)
			),
		};
		const score =
			(Object.keys(parts) as (keyof typeof parts)[]).reduce(
				(s, k) => s + parts[k] * weights[k],
				0
			) / total;
		const reasons = (["bpm", "key", "genre", "artist"] as const)
			.filter((k) => weights[k] && parts[k] >= 0.5)
			.sort((a, b) => parts[b] * weights[b] - parts[a] * weights[a]);
		return { track: tr, score, reasons };
	});

	scored.sort(
		(a, b) =>
			b.score - a.score ||
			(b.track.added_at || 0) - (a.track.added_at || 0) ||
			(a.track.title || "").localeCompare(b.track.title || "")
	);

	// varietà: oltre due brani dello stesso artista si va in fondo (non spariscono,
	// così con filtri stretti si vedono comunque tutti)
	const perArtist = new Map<string, number>();
	const out: Suggestion<T>[] = [];
	const later: Suggestion<T>[] = [];
	for (const s of scored) {
		const main = artistsOf(s.track.artist)[0] || "";
		const n = perArtist.get(main) || 0;
		perArtist.set(main, n + 1);
		(main && n >= MAX_PER_ARTIST ? later : out).push(s);
		if (out.length >= limit) break;
	}
	return [...out, ...later].slice(0, limit);
}
