import { copyFile, mkdir, stat, unlink, writeFile } from "fs/promises";
import { basename, extname, join } from "path";

export interface ExportTrack {
	path: string;
	artist?: string;
	title?: string;
	duration?: number;
}

export interface ExportResult {
	folder: string;
	m3u: string;
	files: string[];
	copied: number;
	skipped: number;
	removed: number;
	missing: string[];
}

/** Nome valido su Windows (niente < > : " / \\ | ? * e niente punto/spazio finale). */
export function safeFileName(name: string, fallback = "Senza titolo"): string {
	const s = name
		// eslint-disable-next-line no-control-regex -- caratteri non ammessi nei nomi file
		.replace(/[<>:"/\\|?*\u0000-\u001f]/g, "_")
		.replace(/\s+/g, " ")
		.trim()
		.replace(/[. ]+$/, "")
		.slice(0, 180);
	return s || fallback;
}

async function fileSize(p: string): Promise<number | null> {
	try {
		return (await stat(p)).size;
	} catch {
		return null;
	}
}

/**
 * Esporta una playlist come cartella: <root>/<Nome>/Artista - Titolo.ext + <Nome>.m3u8
 * (il file .m3u8 si importa in Rekordbox da File > Importa > Importa playlist).
 * I file di un'esportazione precedente che non sono più nella playlist vengono rimossi
 * (solo quelli creati da questa app, elencati in `previous`).
 */
export async function exportPlaylist(
	name: string,
	tracks: ExportTrack[],
	root: string,
	previous: string[] = []
): Promise<ExportResult> {
	const folderName = safeFileName(name, "Playlist");
	const folder = join(root, folderName);
	await mkdir(folder, { recursive: true });

	const used = new Set<string>();
	const files: string[] = [];
	const lines = ["#EXTM3U", `#PLAYLIST:${name}`];
	const missing: string[] = [];
	let copied = 0;
	let skipped = 0;

	for (const tr of tracks) {
		const srcSize = await fileSize(tr.path);
		if (srcSize == null) {
			missing.push(tr.path);
			continue;
		}
		const ext = extname(tr.path).toLowerCase();
		const label =
			tr.artist && tr.title
				? `${tr.artist} - ${tr.title}`
				: basename(tr.path, extname(tr.path));
		const base = safeFileName(label);
		let fname = base + ext;
		for (let i = 2; used.has(fname.toLowerCase()); i++)
			fname = `${base} (${i})${ext}`;
		used.add(fname.toLowerCase());

		const dest = join(folder, fname);
		if ((await fileSize(dest)) === srcSize) skipped++;
		else {
			await copyFile(tr.path, dest);
			copied++;
		}
		files.push(fname);
		lines.push(`#EXTINF:${Math.round(tr.duration || -1)},${label}`, dest);
	}

	let removed = 0;
	const keep = new Set(files.map((f) => f.toLowerCase()));
	for (const old of previous) {
		if (keep.has(old.toLowerCase())) continue;
		try {
			await unlink(join(folder, old));
			removed++;
		} catch {
			// già rimosso dall'utente
		}
	}

	const m3u = join(folder, `${folderName}.m3u8`);
	await writeFile(m3u, lines.join("\r\n") + "\r\n", "utf-8");
	return { folder, m3u, files, copied, skipped, removed, missing };
}
