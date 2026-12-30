import fs from "node:fs";
import path from "node:path";

// Stems fatti con l'app LALAL.AI: riconoscerli e copiarli nella cartella Stems.
// L'app li salva in una cartella per brano, tagliando i nomi dei file a una
// cinquantina di caratteri e togliendo gli apostrofi:
//   Artista - Titolo/Artista - Titolo_no_vocals_split_by_lalalai.flac
// Si accetta anche la forma sciolta "Artista - Titolo (vocals).wav".

export type LalalRole = "vocals" | "instrumental" | "drums";

export interface LalalStem {
	file: string;
	key: string;
	role: LalalRole;
}

const ROLES: Record<string, LalalRole> = {
	vocal: "vocals",
	vocals: "vocals",
	"no vocals": "instrumental",
	accompaniment: "instrumental",
	instrumental: "instrumental",
	drum: "drums",
	drums: "drums",
};
const AUDIO = new Set([".wav", ".flac", ".mp3", ".aiff", ".m4a"]);
/** oltre questa lunghezza il nome del file può essere stato tagliato */
const CUT_LENGTH = 45;

/**
 * Nome di un brano senza estensione → chiave della sua cartella di stems: via
 * spazi e punti finali (Windows non li tiene) e il numero di traccia ("01 - ").
 */
export function cleanTrackKey(name: string): string {
	return name.replace(/[ .]+$/, "").replace(/^\d+\s*-\s*/, "");
}

/** "Titolo_no_vocals_split_by_lalalai" → { name: "Titolo", role: "instrumental" } */
export function parseLalalName(
	base: string
): { name: string; role: LalalRole } | null {
	const match =
		/^(.+?)_((?:no_)?[a-z]+)_split_by_lalalai(?:\s*\(\d+\))?$/i.exec(base) ||
		/^(.+?)\s*\(([^()]+)\)$/.exec(base);
	const role = match && ROLES[match[2].toLowerCase().replace("_", " ")];
	return role ? { name: match[1].trim(), role } : null;
}

/** solo lettere e cifre, senza accenti: "Don't" e "DONT" sono uguali */
const loose = (name: string) =>
	name
		.normalize("NFD")
		.toLowerCase()
		.replace(/[^\p{L}\p{N}]+/gu, "");

/** Cerca il brano della libreria a cui si riferisce un nome di LALAL.AI. */
function trackFinder(trackKeys: Iterable<string>) {
	const exact = new Map<string, string>();
	for (const key of trackKeys)
		if (!exact.has(key.toLowerCase())) exact.set(key.toLowerCase(), key);
	// null: due brani diversi con lo stesso nome semplificato, meglio non scegliere
	const similar = new Map<string, string | null>();
	for (const key of exact.values()) {
		const name = loose(key);
		if (name) similar.set(name, similar.has(name) ? null : key);
	}

	return (fileName: string, folderName?: string): string | null => {
		const names = [fileName, folderName]
			.filter((name) => name !== undefined)
			.map(cleanTrackKey);
		for (const name of names) {
			const key = exact.get(name.toLowerCase());
			if (key) return key;
		}
		for (const name of names) {
			const key = similar.get(loose(name));
			if (key) return key;
		}
		if (fileName.length < CUT_LENGTH) return null;
		const start = loose(cleanTrackKey(fileName));
		const longer = [...similar].filter(([name]) => name.startsWith(start));
		return longer.length === 1 ? longer[0][1] : null;
	};
}

/**
 * Gli stems nella cartella di LALAL.AI (sciolti o in una sottocartella) che
 * appartengono a un brano della libreria, più i nomi di quelli senza brano.
 */
export async function findLalalStems(
	importFolder: string,
	trackKeys: Iterable<string>
): Promise<{ stems: LalalStem[]; unknown: string[] }> {
	const findTrack = trackFinder(trackKeys);
	const stems: LalalStem[] = [];
	const unknown = new Set<string>();

	const add = (dir: string, fileName: string, folderName?: string) => {
		const ext = path.extname(fileName);
		if (!AUDIO.has(ext.toLowerCase())) return;
		const parsed = parseLalalName(path.basename(fileName, ext));
		if (!parsed) return;
		const key = findTrack(parsed.name, folderName);
		if (key)
			stems.push({ file: path.join(dir, fileName), key, role: parsed.role });
		else unknown.add(folderName ?? parsed.name);
	};

	const entries = await fs.promises.readdir(importFolder, {
		withFileTypes: true,
	});
	for (const entry of entries) {
		if (entry.isFile()) add(importFolder, entry.name);
		if (!entry.isDirectory()) continue;
		const dir = path.join(importFolder, entry.name);
		// una sottocartella illeggibile non ferma le altre
		const files = await fs.promises.readdir(dir).catch(() => [] as string[]);
		for (const file of files) add(dir, file, entry.name);
	}
	return { stems, unknown: [...unknown] };
}

/**
 * Copia uno stem nella cartella del brano come "<chiave> [ruolo].ext".
 * Se quel ruolo c'è già non tocca niente e restituisce false.
 */
export async function copyLalalStem(
	{ file, key, role }: LalalStem,
	trackDir: string
): Promise<boolean> {
	const files = await fs.promises.readdir(trackDir).catch(() => [] as string[]);
	if (files.some((name) => name.toLowerCase().includes(`[${role}]`)))
		return false;
	await fs.promises.mkdir(trackDir, { recursive: true });
	// prima con un altro nome: una copia interrotta non deve sembrare uno stem
	const partial = path.join(trackDir, `import-${role}.part`);
	try {
		await fs.promises.copyFile(file, partial);
		await fs.promises.rename(
			partial,
			path.join(trackDir, `${key} [${role}]${path.extname(file).toLowerCase()}`)
		);
	} catch (e) {
		await fs.promises.rm(partial, { force: true }).catch(() => undefined);
		throw e;
	}
	return true;
}
