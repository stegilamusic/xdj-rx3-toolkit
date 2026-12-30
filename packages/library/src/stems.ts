import got, { type Got } from "got";
import fs from "fs";
import { mkdir } from "fs/promises";
import { join, basename, extname } from "path";
import { pipeline } from "stream/promises";
import { getCACertificates } from "tls";

/**
 * Gestione stems (vocal/inst/drums) via LALAL.AI, usata sia per
 * mostrare in libreria quali stems esistono per un brano, sia come
 * base per generare il file .rx3stem letto dalla mod RX3
 * (la codifica binaria finale resta a cura di rx3-bridge/rx3stem.py). Il basso non e' supportato
 * come stem separato dalla console (ne' dalla mod RX3 ne' da questa
 * app): resta sempre dentro l'instrumentale ricostruito in console.
 */

export type StemRole = "vocals" | "drums" | "instrumental";
const DISK_STEM_ROLES: readonly StemRole[] = [
	"vocals",
	"drums",
	"instrumental",
];
export const STEM_ROLES: StemRole[] = ["vocals", "drums", "instrumental"];

export type StemPresence = Record<StemRole, boolean>;

function emptyPresence(): StemPresence {
	return { vocals: false, drums: false, instrumental: false };
}

/**
 * Cartella dove vengono salvati gli stems di un brano, dentro la cartella
 * stems scelta nelle impostazioni. La chiave e' il nome del file del brano
 * senza estensione ("Artista - Titolo"), non l'id interno del database:
 * cosi' la cartella si riconosce a colpo d'occhio e combacia con
 * l'organizzazione usata anche quando gli stems vengono scaricati a mano da
 * LALAL.AI (es. "Artista - Titolo/Artista - Titolo [vocals].flac").
 */
export function stemsDirFor(stemsFolder: string, trackKey: string): string {
	return join(stemsFolder, trackKey);
}

/** Riferimento minimo a un brano per le funzioni di questo modulo: l'id serve
 * solo per restituire la mappa dei risultati, la chiave per cercare i file. */
export interface StemTrackRef {
	id: number;
	key: string;
}

/**
 * I file di una cartella, riletti ogni volta; vuoto se la cartella non c'e'.
 * La data della cartella non dice se e' cambiata: su exFAT (dischi esterni e
 * chiavette) resta quella di prima anche quando vi si aggiunge un file.
 */
export async function listFolder(dir: string): Promise<string[]> {
	return fs.promises.readdir(dir).catch(() => []);
}

/**
 * Esegue fn su ogni elemento con al massimo "concurrency" chiamate in volo
 * insieme, invece che una alla volta: per migliaia di brani, dominati dalla
 * latenza del disco per ogni cartella controllata, riduce di molto il tempo
 * totale senza cambiare cosa viene controllato.
 */
async function mapWithConcurrency<T>(
	items: T[],
	concurrency: number,
	fn: (item: T) => Promise<void>
): Promise<void> {
	let next = 0;
	async function worker() {
		for (;;) {
			const i = next++;
			if (i >= items.length) return;
			await fn(items[i]);
		}
	}
	await Promise.all(
		Array.from({ length: Math.min(concurrency, items.length) }, worker)
	);
}

/**
 * Controlla, per più brani in una sola scansione della cartella, quali stems
 * sono già stati separati. Pensata per la vista Library (una chiamata per
 * l'intera lista visibile, non una per brano).
 */
export async function getStemPresence(
	stemsFolder: string | undefined,
	tracks: StemTrackRef[]
): Promise<Record<number, StemPresence>> {
	const out: Record<number, StemPresence> = {};
	if (!stemsFolder) return out;
	await mapWithConcurrency(tracks, 16, async ({ id, key }) => {
		const dir = stemsDirFor(stemsFolder, key);
		const presence = emptyPresence();
		const files = await listFolder(dir);
		for (const f of files) {
			const lower = f.toLowerCase();
			const role = DISK_STEM_ROLES.find((r) => lower.includes(`[${r}]`));
			if (role) presence[role] = true;
		}
		// L'instrumental è presente come file oppure, in mancanza, deducibile dal vocal.
		if (!presence.instrumental) presence.instrumental = presence.vocals;
		out[id] = presence;
	});
	return out;
}

// ---------- client LALAL.AI ----------

const LALAL_BASE = "https://www.lalal.ai/api";
// Gli antivirus che controllano il traffico lo firmano con un certificato loro:
// il sistema lo conosce, Node da solo no. Ci si fida di tutti e due gli elenchi,
// e il controllo resta acceso perché qui passa la chiave dell'utente.
let client: Got | undefined;
function lalal(): Got {
	client ??= got.extend({
		https: {
			certificateAuthority: [
				...new Set([
					...getCACertificates("default"),
					...getCACertificates("system"),
				]),
			],
		},
	});
	return client;
}
// La nostra nomenclatura (vocals/drums) verso quella di LALAL.AI ("drum", non "drums").
const LALAL_STEM_PARAM: Record<"vocals" | "drums", string> = {
	vocals: "vocals",
	drums: "drum",
};

export class LalalApiError extends Error {}

function authHeaders(apiKey: string) {
	return { Authorization: `license ${apiKey}` };
}

export interface LalalLimits {
	/** Email dell'account LALAL.AI a cui appartiene la chiave. */
	email: string;
	/** Nome del piano attivo (es. "Pro"), come restituito da LALAL.AI. */
	option: string;
	/** Minuti totali del piano (per mese, se abbonamento). */
	processDurationLimit: number;
	/** Minuti gia' usati. */
	processDurationUsed: number;
	/** Minuti rimanenti: quello che interessa mostrare prima di separare. */
	processDurationLeft: number;
	/** Data di rinnovo del piano (ISO 8601), se fornita dall'API. */
	renewDate?: string;
}

/**
 * Minuti di separazione rimanenti sull'account LALAL.AI, e dati dell'account
 * (email, piano) usati per confermare che la chiave inserita e' valida -
 * Endpoint "v0" (stesso stile di upload/split/check, non autenticato con
 * l'header Authorization ma con la chiave in query string).
 */
export async function lalalGetLimits(apiKey: string): Promise<LalalLimits> {
	const res = await lalal()(`https://www.lalal.ai/billing/get-limits/`, {
		searchParams: { key: apiKey },
		responseType: "json",
	}).json<any>();
	if (res.status === "error")
		throw new LalalApiError(res.error || "chiave API LALAL.AI non valida");
	return {
		email: res.email || "",
		option: res.option || "",
		processDurationLimit: Number(res.process_duration_limit) || 0,
		processDurationUsed: Number(res.process_duration_used) || 0,
		processDurationLeft: Number(res.process_duration_left) || 0,
		renewDate:
			res.renew_date || res.renewal_date || res.next_renew_date || undefined,
	};
}

async function lalalUpload(
	apiKey: string,
	filePath: string
): Promise<{ id: string; size: number; duration: number }> {
	const name = basename(filePath);
	const body = await fs.promises.readFile(filePath);
	const res = await lalal()
		.post(`${LALAL_BASE}/upload/`, {
			headers: {
				...authHeaders(apiKey),
				"Content-Disposition": `attachment; filename="${name}"`,
			},
			body,
			responseType: "json",
		})
		.json<any>();
	if (res.status === "error")
		throw new LalalApiError(res.error || "upload LALAL.AI fallito");
	return { id: res.id, size: res.size, duration: res.duration };
}

async function lalalStartSplit(
	apiKey: string,
	id: string,
	stem: string
): Promise<void> {
	const res = await lalal()
		.post(`${LALAL_BASE}/split/`, {
			headers: authHeaders(apiKey),
			form: { params: JSON.stringify([{ id, stem }]) },
			responseType: "json",
		})
		.json<any>();
	if (res.status === "error")
		throw new LalalApiError(res.error || "split LALAL.AI fallito");
}

interface LalalCheckResult {
	status: string;
	name?: string;
	error?: string;
	task?: {
		state: "success" | "error" | "progress" | "cancelled";
		progress?: number;
		error?: string;
	} | null;
	split?: { stem: string; stem_track: string; back_track: string } | null;
}

async function lalalCheck(
	apiKey: string,
	id: string
): Promise<LalalCheckResult> {
	const res = await lalal()
		.post(`${LALAL_BASE}/check/`, {
			headers: authHeaders(apiKey),
			form: { id },
			responseType: "json",
		})
		.json<any>();
	if (res.status === "error")
		throw new LalalApiError(res.error || "verifica LALAL.AI fallita");
	return (
		res.result?.[id] ?? {
			status: "error",
			error: "risposta inattesa da LALAL.AI",
		}
	);
}

async function lalalPollUntilDone(
	apiKey: string,
	id: string,
	onProgress?: (percent: number) => void,
	{ timeoutMs = 10 * 60 * 1000, intervalMs = 4000 } = {}
): Promise<NonNullable<LalalCheckResult["split"]>> {
	const deadline = Date.now() + timeoutMs;
	for (;;) {
		const result = await lalalCheck(apiKey, id);
		const state = result.task?.state;
		if (state === "success" && result.split) return result.split;
		if (state === "error" || state === "cancelled")
			throw new LalalApiError(
				result.task?.error ||
					result.error ||
					"separazione LALAL.AI non riuscita"
			);
		if (onProgress && typeof result.task?.progress === "number")
			onProgress(result.task.progress);
		if (Date.now() > deadline)
			throw new LalalApiError("timeout in attesa di LALAL.AI");
		await new Promise((r) => setTimeout(r, intervalMs));
	}
}

async function downloadTo(url: string, destPath: string): Promise<void> {
	await mkdir(join(destPath, ".."), { recursive: true });
	await pipeline(lalal().stream(url), fs.createWriteStream(destPath));
}

function extFromUrl(url: string): string {
	try {
		const ext = extname(new URL(url).pathname);
		return ext && ext.length <= 5 ? ext : ".wav";
	} catch {
		return ".wav";
	}
}

/**
 * Separa un brano in vocal/drums usando l'account LALAL.AI Pro
 * dell'utente, e salva i file nella cartella stems configurata nelle
 * impostazioni, con lo stesso schema di nome usato per gli stems scaricati
 * a mano ("Titolo [ruolo].ext"). L'instrumental non viene mai
 * scaricata/salvata come file: la console la ricava da sola a partire dal
 * solo vocal (stesso principio del toggle vocal/instrumental sui pad della
 * mesa), quindi risulta disponibile in automatico appena il vocal è pronto.
 *
 * Ogni ruolo richiede un upload+split separato: l'API LALAL.AI tiene un solo
 * risultato di split attivo per ogni file caricato, quindi non è possibile
 * chiedere più stems dello stesso file con un solo upload.
 */
export async function lalalSeparateTrack(
	apiKey: string,
	trackKey: string,
	trackPath: string,
	outDir: string,
	roles: readonly ("vocals" | "drums")[] = ["vocals", "drums"],
	onProgress?: (role: StemRole, percent: number) => void
): Promise<StemPresence> {
	await mkdir(outDir, { recursive: true });
	const presence = emptyPresence();

	// Non richiedere a LALAL.AI uno stem che è già stato separato in
	// precedenza (minuti dell'account altrimenti sprecati inutilmente).
	const existingFiles = await fs.promises
		.readdir(outDir)
		.catch(() => [] as string[]);
	for (const r of DISK_STEM_ROLES) {
		if (existingFiles.some((f) => f.toLowerCase().includes(`[${r}]`)))
			presence[r] = true;
	}

	for (const role of roles) {
		if (presence[role]) continue; // già separato, non rifarlo
		const apiStem = LALAL_STEM_PARAM[role];
		const { id } = await lalalUpload(apiKey, trackPath);
		await lalalStartSplit(apiKey, id, apiStem);
		const split = await lalalPollUntilDone(apiKey, id, (p) =>
			onProgress?.(role, p)
		);

		const stemExt = extFromUrl(split.stem_track);
		await downloadTo(
			split.stem_track,
			join(outDir, `${trackKey} [${role}]${stemExt}`)
		);
		presence[role] = true;

		// Salva anche l'instrumental (back_track) se stiamo separando il vocal
		// e non è già presente su disco.
		if (role === "vocals" && !presence.instrumental) {
			const instExt = extFromUrl(split.back_track);
			await downloadTo(
				split.back_track,
				join(outDir, `${trackKey} [instrumental]${instExt}`)
			);
			presence.instrumental = true;
		}
	}

	if (!presence.instrumental) presence.instrumental = presence.vocals;
	return presence;
}
