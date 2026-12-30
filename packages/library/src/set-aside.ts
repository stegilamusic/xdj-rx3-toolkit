import { access, mkdir, rename } from "node:fs/promises";
import { basename, extname, join } from "node:path";
import type { LibraryTrack } from "./types.js";

/** Dentro la cartella della musica; la scansione la salta (IGNORED_FOLDERS). */
export const DUPLICATES_FOLDER = "_Duplicates";

const exists = (path: string) =>
	access(path).then(
		() => true,
		() => false
	);

/** un nome libero nella cartella: "brano.mp3", poi "brano (2).mp3"… */
async function freePath(folder: string, name: string): Promise<string> {
	const extension = extname(name);
	const stem = basename(name, extension);
	let path = join(folder, name);
	for (let n = 2; await exists(path); n++)
		path = join(folder, `${stem} (${n})${extension}`);
	return path;
}

/**
 * Mette da parte i doppioni scelti dall'utente: li sposta in "_Duplicates" senza
 * eliminare né sovrascrivere nulla. Un file che non si può spostare resta dov'è.
 */
export async function setAsideDuplicates(
	library: string,
	tracks: Pick<LibraryTrack, "path">[]
): Promise<{ moved: number; failed: number }> {
	const folder = join(library, DUPLICATES_FOLDER);
	await mkdir(folder, { recursive: true });
	let moved = 0;
	for (const { path } of tracks) {
		try {
			await rename(path, await freePath(folder, basename(path)));
			moved++;
		} catch (error) {
			console.error("[library] doppione non spostato:", error);
		}
	}
	return { moved, failed: tracks.length - moved };
}
