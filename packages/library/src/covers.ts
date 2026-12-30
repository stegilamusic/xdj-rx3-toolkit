import { createHash } from "crypto";
import { access, mkdir, readFile, readdir, writeFile } from "fs/promises";
import { join } from "path";
import { parseFile } from "music-metadata";

/** Nomi file usati come copertina di cartella (confronto case-insensitive). */
const FOLDER_COVER_NAMES = ["cover", "folder", "front", "albumart", "album"];
const IMAGE_EXT = /\.(jpe?g|png|webp)$/i;

/** Id copertina valido: sha1 + estensione. Usato anche per validare le richieste dal renderer. */
export const COVER_ID_RE = /^[a-f0-9]{40}\.(jpg|png|webp)$/;

function extFromMime(mime?: string): string {
	if (mime === "image/png") return ".png";
	if (mime === "image/webp") return ".webp";
	return ".jpg";
}

/**
 * Salva l'immagine nella cartella copertine con nome = sha1 del contenuto,
 * così una copertina condivisa da tutto un album viene scritta una volta sola.
 */
export async function saveCover(
	data: Uint8Array,
	mime: string | undefined,
	coversFolder: string
): Promise<string> {
	const id = createHash("sha1").update(data).digest("hex") + extFromMime(mime);
	const dest = join(coversFolder, id);
	try {
		await access(dest);
	} catch {
		await mkdir(coversFolder, { recursive: true });
		await writeFile(dest, data);
	}
	return id;
}

const folderCoverCache = new Map<string, string | null>();

export function clearFolderCoverCache() {
	folderCoverCache.clear();
}

/** Cerca cover.jpg / folder.jpg / front.png ... nella cartella del brano. */
export async function findFolderCover(
	folder: string,
	coversFolder: string
): Promise<string | null> {
	if (folderCoverCache.has(folder)) return folderCoverCache.get(folder)!;
	let id: string | null = null;
	try {
		const entries = await readdir(folder);
		const match = entries.find((name) => {
			if (!IMAGE_EXT.test(name)) return false;
			const stem = name.replace(IMAGE_EXT, "").toLowerCase();
			return FOLDER_COVER_NAMES.includes(stem);
		});
		if (match) {
			const data = await readFile(join(folder, match));
			const mime = /\.png$/i.test(match)
				? "image/png"
				: /\.webp$/i.test(match)
					? "image/webp"
					: "image/jpeg";
			id = await saveCover(data, mime, coversFolder);
		}
	} catch {
		id = null;
	}
	folderCoverCache.set(folder, id);
	return id;
}

/** Compatibilità: estrae la copertina incorporata e restituisce il percorso del file salvato. */
export async function extractCover(
	trackPath: string,
	coversFolder: string
): Promise<string | null> {
	try {
		const metadata = await parseFile(trackPath);
		const pic = metadata.common.picture?.[0];
		if (!pic) return null;
		const id = await saveCover(pic.data, pic.format, coversFolder);
		return join(coversFolder, id);
	} catch {
		return null;
	}
}

export async function hasEmbeddedCover(trackPath: string): Promise<boolean> {
	try {
		const metadata = await parseFile(trackPath);
		return (metadata.common.picture?.length ?? 0) > 0;
	} catch {
		return false;
	}
}
