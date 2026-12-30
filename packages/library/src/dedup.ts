import type { LibraryTrack, DuplicateGroup } from "./types.js";

/**
 * Parole che indicano una versione diversa dello stesso brano:
 * "Titolo (X Remix)" e "Titolo (Radio Edit)" NON sono duplicati di "Titolo".
 */
const VERSION_WORDS =
	/\b(remix|rmx|edit|mix|vip|bootleg|rework|re-?work|flip|dub|version|extended|radio|club|instrumental|acapella|a cappella|live|mashup|remaster(ed)?|cover|demo|intro|outro|clean|dirty|explicit|sped up|slowed)\b/i;

function normalize(s: string): string {
	return s.toLowerCase().replace(/[^\p{L}\p{N}]/gu, "");
}

/** Testo tra parentesi/dopo " - " che descrive la versione, es. "fisher remix", "radio edit". */
function versionOf(text: string): string {
	const parts: string[] = [];
	for (const m of text.matchAll(/[([]([^)\]]+)[)\]]/g)) parts.push(m[1]);
	const dash = text.split(/\s+-\s+/).slice(1);
	parts.push(...dash);
	const versions = parts
		.filter(
			(p) => VERSION_WORDS.test(p) && !/^original( mix)?$/i.test(p.trim())
		)
		.map(normalize)
		.sort();
	return versions.join("+");
}

/** Titolo senza le parti di versione/feat, per confrontare il "brano base". */
function baseTitle(title: string): string {
	return normalize(
		title
			.replace(/[([][^)\]]*[)\]]/g, " ")
			.replace(/\s+-\s+.*$/, " ")
			.replace(/\b(feat|ft|featuring)\.?\s.*$/i, " ")
	);
}

function primaryArtist(artist?: string): string {
	return normalize(
		(artist || "").split(/,|&|\/| x | feat\.? | ft\.? /i)[0] || ""
	);
}

function keyOf(track: LibraryTrack): string | null {
	const fileTitle = track.filename.replace(/\.[^.]+$/, "");
	const title = track.title || fileTitle;
	const artist = primaryArtist(track.artist);
	const base = baseTitle(title);
	if (!base) return null;
	// la versione può stare nel titolo del tag o solo nel nome file
	const version = versionOf(title) || versionOf(fileTitle);
	return `${artist}|${base}|${version}`;
}

/**
 * Più alto = copia consigliata da tenere.
 * 1. appartiene a un album vero (in libreria ci sono altri brani dello stesso album, nella stessa cartella)
 * 2. ha un album diverso dal titolo (i singoli hanno spesso album = titolo)
 * 3. lossless, poi bitrate
 */
function scorer(all: LibraryTrack[]) {
	const albumSize = new Map<string, number>();
	const albumKey = (t: LibraryTrack) =>
		`${(t.album || "").trim().toLowerCase()}|${(t.folder || "").toLowerCase()}`;
	for (const t of all) {
		if (t.album)
			albumSize.set(albumKey(t), (albumSize.get(albumKey(t)) || 0) + 1);
	}
	return (t: LibraryTrack) => {
		const size = t.album ? albumSize.get(albumKey(t)) || 1 : 0;
		const realAlbum = size >= 3 ? 1 : 0;
		const albumNotTitle =
			t.album && normalize(t.album) !== baseTitle(t.title || "") ? 1 : 0;
		return (
			realAlbum * 10_000_000 +
			albumNotTitle * 1_000_000 +
			(t.album ? 500_000 : 0) +
			(t.lossless ? 100_000 : 0) +
			(t.bitrate ?? 0)
		);
	};
}

/** Divide un gruppo in sottogruppi con durata simile (±4 s): durate diverse = versioni diverse. */
function splitByDuration(list: LibraryTrack[]): LibraryTrack[][] {
	const sorted = [...list].sort(
		(a, b) => (a.duration ?? 0) - (b.duration ?? 0)
	);
	const clusters: LibraryTrack[][] = [];
	for (const t of sorted) {
		const last = clusters[clusters.length - 1];
		const ref = last?.[last.length - 1];
		if (
			last &&
			(!t.duration ||
				!ref?.duration ||
				Math.abs(t.duration - ref.duration) <= 4)
		)
			last.push(t);
		else clusters.push([t]);
	}
	return clusters;
}

export function findDuplicates(tracks: LibraryTrack[]): DuplicateGroup[] {
	const score = scorer(tracks);
	const groups = new Map<string, LibraryTrack[]>();
	for (const track of tracks) {
		const key = keyOf(track);
		if (!key) continue;
		if (!groups.has(key)) groups.set(key, []);
		groups.get(key)!.push(track);
	}

	const duplicates: DuplicateGroup[] = [];
	for (const [key, list] of groups) {
		if (list.length < 2) continue;
		splitByDuration(list).forEach((cluster, i) => {
			if (cluster.length < 2) return;
			cluster.sort((a, b) => score(b) - score(a));
			duplicates.push({ key: i ? `${key}#${i}` : key, tracks: cluster });
		});
	}
	return duplicates;
}
