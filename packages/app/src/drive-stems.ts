import fs from "node:fs";
import path from "node:path";

// Dalla pagina Stems alla chiavetta: per ogni brano che rekordbox ha esportato
// in "Contents" si copia in RX3_STEMS il .rx3stem già pronto. La console lo
// cerca con il nome del brano sulla chiavetta, che può essere diverso da quello
// in libreria: rekordbox taglia i nomi lunghi.

/** Caratteri che rekordbox tiene del nome di un file (app/stems/rekordbox.py). */
const EXPORT_NAME_LENGTH = 44;
const AUDIO = new Set([
	".mp3",
	".flac",
	".wav",
	".aif",
	".aiff",
	".m4a",
	".aac",
]);

export interface StemCopy {
	from: string;
	to: string;
	bytes: number;
}

export interface DrivePlan {
	/** brani esportati sulla chiavetta */
	tracks: number;
	/** quanti hanno già i loro stems sulla chiavetta */
	done: number;
	/** pronti nell'app e non ancora sulla chiavetta, o cambiati */
	copies: StemCopy[];
}

const baseName = (file: string) => path.basename(file, path.extname(file));

const cut = (name: string) =>
	[...name.normalize("NFC").replace(/[/:]/g, "_")]
		.slice(0, EXPORT_NAME_LENGTH)
		.join("");

/** Per confrontare un brano della libreria con uno esportato. */
const exportKey = (name: string) => cut(name).toLowerCase();

/** I brani esportati da rekordbox, senza estensione. */
async function exportedTracks(drive: string): Promise<string[]> {
	const files = await fs.promises
		.readdir(path.join(drive, "Contents"), {
			recursive: true,
			withFileTypes: true,
		})
		.catch(() => []);
	return files
		.filter(
			(file) =>
				file.isFile() &&
				!file.name.startsWith(".") &&
				AUDIO.has(path.extname(file.name).toLowerCase())
		)
		.map((file) => baseName(file.name));
}

/**
 * Cosa manca sulla chiavetta. `prepared` dà il .rx3stem pronto di un brano
 * della libreria, o null.
 */
export async function planDrive(
	drive: string,
	library: Iterable<string>,
	prepared: (track: string) => Promise<string | null>
): Promise<DrivePlan> {
	const byName = new Map<string, Set<string>>();
	for (const track of library) {
		const name = exportKey(baseName(track));
		byName.set(name, (byName.get(name) ?? new Set()).add(track));
	}
	const names = new Map<string, string>();
	for (const name of await exportedTracks(drive))
		names.set(name.toLowerCase(), name);
	const plan: DrivePlan = { tracks: names.size, done: 0, copies: [] };
	const copies = await Promise.all(
		[...names.values()].map(async (name): Promise<StemCopy | null> => {
			const ready = new Set<string>();
			for (const track of byName.get(exportKey(name)) ?? []) {
				const from = await prepared(track);
				if (from) ready.add(from);
			}
			// due brani diversi con lo stesso inizio: non si può sapere quale sia
			const [from] = ready.size === 1 ? ready : [];
			const to = path.join(drive, "RX3_STEMS", `${name}.rx3stem`);
			const [stat, there] = await Promise.all(
				[from, to].map((file) =>
					file ? fs.promises.stat(file).catch(() => null) : null
				)
			);
			// le chiavette FAT arrotondano l'ora a due secondi
			const same =
				there &&
				(!stat ||
					(there.size === stat.size && there.mtimeMs >= stat.mtimeMs - 2000));
			if (same) plan.done++;
			return from && stat && !same ? { from, to, bytes: stat.size } : null;
		})
	);
	plan.copies = copies.filter((copy) => copy !== null);
	return plan;
}

/** Il file di un brano sulla chiavetta, anche se non è ancora stato esportato. */
export async function stemTarget(
	drive: string,
	track: string
): Promise<string> {
	const key = exportKey(baseName(track));
	const names = await exportedTracks(drive);
	const name = names.find((exported) => exportKey(exported) === key);
	return path.join(
		drive,
		"RX3_STEMS",
		`${name ?? cut(baseName(track))}.rx3stem`
	);
}

/** Spazio che manca sulla chiavetta per la copia, 0 se basta. */
export async function missingSpace(
	drive: string,
	copies: StemCopy[]
): Promise<number> {
	const { bavail, bsize } = await fs.promises.statfs(drive);
	const needed = copies.reduce((sum, { bytes }) => sum + bytes, 0);
	return Math.max(0, needed - bavail * bsize);
}

/** Copia un file per volta: sulla chiavetta arriva intero o non arriva. */
export async function copyStem({
	from,
	to,
}: Omit<StemCopy, "bytes">): Promise<void> {
	const partial = `${to}.partial`;
	await fs.promises.mkdir(path.dirname(to), { recursive: true });
	try {
		await fs.promises.copyFile(from, partial);
		await fs.promises.rename(partial, to);
	} finally {
		await fs.promises.rm(partial, { force: true });
	}
}
