import { basename } from "path";

/** Valori di "artista" che non sono veri artisti. */
const JUNK_ARTISTS = new Set([
	"unknown",
	"unknown artist",
	"artista sconosciuto",
	"sconosciuto",
	"<unknown>",
	"various",
	"various artists",
	"va",
	"artist",
	"n/a",
	"-",
]);

export function isValidArtist(value: unknown): value is string {
	if (typeof value !== "string") return false;
	const s = value.trim();
	if (!s) return false;
	if (/^\d+$/.test(s)) return false; // numero traccia finito nel campo artista
	return !JUNK_ARTISTS.has(s.toLowerCase());
}

function norm(s: string): string {
	return s.toLowerCase().replace(/[^\p{L}\p{N}]/gu, "");
}

/**
 * Ricava artista/titolo dal nome file.
 * Gestisce "Artista - Titolo", "01 - Artista - Titolo", "01. Titolo", "A1 - Titolo".
 */
export function parseFilename(filename: string): {
	artist?: string;
	title: string;
} {
	let base = basename(filename)
		.replace(/\.[^/.]+$/, "")
		.trim();
	// numero traccia iniziale: "01 - ", "01. ", "1_", "A1 - ", "(01) "
	base = base.replace(/^\(?(?:\d{1,3}|[A-Da-d]\d{1,2})\)?\s*[-._)]\s*/, "");
	base = base.replace(/^\(\d{1,3}\)\s+/, "");
	const parts = base.split(/\s+[-–—]\s+/);
	if (parts.length >= 2 && isValidArtist(parts[0])) {
		return {
			artist: parts[0].trim(),
			title: parts.slice(1).join(" - ").trim(),
		};
	}
	return { title: base };
}

interface CommonLike {
	artist?: string;
	artists?: string[];
	albumartist?: string;
	title?: string;
}

/**
 * Sceglie il nome artista migliore:
 * 1. tag artista/i (ricompone "AC/DC" se il parser ID3v2.3 l'ha spezzato in "AC" + "DC")
 * 2. album artist (se valido)
 * 3. nome file
 */
export function resolveArtist(common: CommonLike, filename: string): string {
	const fromFile = parseFilename(filename).artist;

	const raw = common.artists?.length
		? common.artists
		: common.artist
			? [common.artist]
			: [];
	const artists: string[] = [];
	for (const a of raw) {
		const s = String(a).trim();
		if (
			isValidArtist(s) &&
			!artists.some((x) => x.toLowerCase() === s.toLowerCase())
		)
			artists.push(s);
	}

	// Il parser ID3v2.3 divide sul carattere "/": "AC/DC" diventa ["AC", "DC"]
	if (
		artists.length > 1 &&
		fromFile &&
		norm(artists.join("")) === norm(fromFile)
	) {
		return artists.join("/");
	}
	if (artists.length === 2 && artists.every((a) => a.length <= 3)) {
		return artists.join("/");
	}
	if (artists.length) return artists.join(", ");
	if (isValidArtist(common.albumartist)) return common.albumartist.trim();
	return fromFile ?? "";
}

export function resolveTitle(common: CommonLike, filename: string): string {
	const t = common.title?.trim();
	return t || parseFilename(filename).title;
}

/** Etichetta breve del formato: MP3, FLAC, AAC, ALAC, WAV, AIFF, OGG, OPUS, WMA. */
export function formatLabel(
	codec: string | undefined,
	container: string | undefined,
	ext: string
): string {
	const c = `${codec ?? ""} ${container ?? ""}`.toLowerCase();
	if (c.includes("layer 3") || c.includes("mp3")) return "MP3";
	if (c.includes("flac")) return "FLAC";
	if (c.includes("alac")) return "ALAC";
	if (c.includes("aac") || c.includes("mp4a")) return "AAC";
	if (c.includes("opus")) return "OPUS";
	if (c.includes("vorbis") || c.includes("ogg")) return "OGG";
	if (c.includes("aiff")) return "AIFF";
	if (c.includes("pcm") || c.includes("wave")) return "WAV";
	if (c.includes("wma") || c.includes("asf")) return "WMA";
	return ext.replace(".", "").toUpperCase();
}
