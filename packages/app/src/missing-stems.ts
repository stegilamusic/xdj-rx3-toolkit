import fs from "node:fs";
import path from "node:path";

// Cartella "Missing Stems": i brani della libreria a cui mancano gli stems,
// divisi per stem mancante, da trascinare nell'app LALAL.AI. Dentro ci sono solo
// collegamenti fisici (hard link) ai brani: non occupano spazio, e togliendone
// uno il brano resta dov'è.

const AUDIO = new Set([
	".mp3",
	".flac",
	".wav",
	".aif",
	".aiff",
	".m4a",
	".aac",
	".ogg",
	".opus",
]);

/** Il disco non ha collegamenti fisici (exFAT, FAT32, molte cartelle di rete). */
export class LinksUnsupported extends Error {}

/**
 * Allinea la cartella ai brani indicati. Toglie solo i collegamenti: un file
 * che esiste soltanto qui l'ha messo l'utente, e non si tocca.
 */
export async function syncLinks(
	dir: string,
	tracks: Iterable<string>
): Promise<void> {
	const wanted = new Map<string, string>();
	for (const track of tracks) {
		const name = path.basename(track).toLowerCase();
		if (!wanted.has(name)) wanted.set(name, track);
	}
	await fs.promises.mkdir(dir, { recursive: true });
	for (const name of await fs.promises.readdir(dir)) {
		if (wanted.delete(name.toLowerCase())) continue;
		if (!AUDIO.has(path.extname(name).toLowerCase())) continue;
		const file = path.join(dir, name);
		const stat = await fs.promises.lstat(file).catch(() => null);
		if (stat?.isFile() && stat.nlink > 1)
			await fs.promises.unlink(file).catch(() => undefined);
	}
	for (const track of wanted.values()) {
		try {
			await fs.promises.link(track, path.join(dir, path.basename(track)));
		} catch (error) {
			const { code } = error as NodeJS.ErrnoException;
			// brano sparito nel frattempo, o già messo: si va avanti
			if (code === "ENOENT" || code === "EEXIST") continue;
			// niente cartelle vuote su un disco dove non servono
			for (const empty of [dir, path.dirname(dir)])
				await fs.promises.rmdir(empty).catch(() => undefined);
			throw new LinksUnsupported(code);
		}
	}
}
