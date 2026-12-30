// Lavori in background, senza interfaccia (partono all'avvio da App.vue e dopo ogni scansione):
// 1. BPM e tonalità dei brani che non li hanno (Essentia)
// 2. punteggio qualità "Can I Mix It?" dei brani non ancora analizzati
// 3. ricerca dei duplicati
// I risultati vengono salvati nel database e annunciati con gli eventi
// "library:analysis", "library:quality" e "library:duplicates".

import { ANALYSIS_VERSION, analyzeAudio } from "@/utils/library-analysis";
import { analyzeQuality, QUALITY_VERSION } from "@/utils/quality-check";
import { emitter } from "@/utils/emitter";
import { reactive, ref } from "vue";
import { setFavoritesFrom } from "@/utils/library-favorites";
import { toast } from "@/utils/toasts";
import i18n from "@/plugins/i18n";
import { loadPlaylists } from "@/utils/library-playlists";
import { errorText } from "@/utils/error-text";

export interface AnalysisEvent {
	path: string;
	bpm: number | null;
	key: string | null;
}

export interface QualityEvent {
	path: string;
	score: number;
	verdict: string;
}

interface PendingTrack {
	path: string;
	filename?: string;
	bpm?: number;
	musical_key?: string;
	key_source?: string;
	analysis_version?: number;
	quality_score?: number;
	quality_version?: number;
}

type Job = { kind: "analysis" | "quality"; path: string; filename: string };

/** Stato visibile alle viste (es. duplicati trovati all'avvio). */
export const background = reactive({
	duplicates: null as { key: string; tracks: any[] }[] | null,
	analysisPending: 0,
	qualityPending: 0,
});

const analysisQueue: Job[] = [];
const qualityQueue: Job[] = [];
const queued = new Set<string>();
/** file che non si sono decodificati in questa sessione: ritentati al prossimo avvio */
const failedThisSession = new Set<string>();
let running = false;

function api() {
	return typeof window !== "undefined" ? window.api : undefined;
}

export function needsAnalysis(tr: PendingTrack): boolean {
	if (tr.analysis_version === ANALYSIS_VERSION) return false;
	// manca qualcosa, oppure la tonalità viene da un'analisi più vecchia
	return !tr.bpm || !tr.musical_key || tr.key_source === "analysis";
}

export function needsQuality(tr: PendingTrack): boolean {
	return tr.quality_score == null || tr.quality_version !== QUALITY_VERSION;
}

function push(list: Job[], kind: Job["kind"], tr: PendingTrack) {
	const id = kind + tr.path;
	if (queued.has(id) || failedThisSession.has(id)) return;
	queued.add(id);
	list.push({
		kind,
		path: tr.path,
		filename: tr.filename || tr.path.split(/[\\/]/).pop() || "",
	});
}

/** BPM e tonalità mancanti (hanno la precedenza sul controllo qualità). */
export function enqueueAnalysis(tracks: PendingTrack[]) {
	for (const tr of tracks)
		if (needsAnalysis(tr)) push(analysisQueue, "analysis", tr);
	update();
	void run();
}

/** Punteggio Can I Mix It? per i brani che non l'hanno ancora. */
export function enqueueQuality(tracks: PendingTrack[]) {
	for (const tr of tracks)
		if (needsQuality(tr)) push(qualityQueue, "quality", tr);
	update();
	void run();
}

function update() {
	background.analysisPending = analysisQueue.length;
	background.qualityPending = qualityQueue.length;
}

/** Attende che il thread principale sia libero, per non rallentare l'interfaccia. */
function idle(): Promise<void> {
	return new Promise((resolve) => {
		const ric = (window as any).requestIdleCallback;
		if (ric) ric(() => resolve(), { timeout: 2000 });
		else setTimeout(resolve, 50);
	});
}

async function readAudio(path: string): Promise<Uint8Array> {
	const bytes: Uint8Array | null = await api()!.invoke(
		"library:readAudio",
		path
	);
	if (!bytes) throw new Error("file non leggibile");
	return bytes;
}

async function runAnalysis(job: Job) {
	const result = await analyzeAudio(await readAudio(job.path));
	await api()!
		.invoke("library:saveAnalysis", job.path, {
			...result,
			version: ANALYSIS_VERSION,
		})
		.catch(() => {});
	emitter.emit("library:analysis", {
		path: job.path,
		...result,
	} as AnalysisEvent);
}

async function runQuality(job: Job) {
	const r = await analyzeQuality(
		await readAudio(job.path),
		job.filename,
		i18n.global.locale.value
	);
	await api()!
		.invoke("library:saveQuality", job.path, {
			score: r.score,
			verdict: r.verdictText,
			version: QUALITY_VERSION,
		})
		.catch(() => {});
	emitter.emit("library:quality", {
		path: job.path,
		score: r.score,
		verdict: r.verdictText,
	} as QualityEvent);
}

async function run() {
	if (running || !api()) return;
	running = true;
	try {
		for (;;) {
			// file irraggiungibili: si riprende quando la cartella torna
			if (libraryReach.unreachable) break;
			const job = analysisQueue.shift() || qualityQueue.shift();
			if (!job) break;
			update();
			await idle();
			queued.delete(job.kind + job.path);
			try {
				if (job.kind === "analysis") await runAnalysis(job);
				else await runQuality(job);
			} catch {
				failedThisSession.add(job.kind + job.path);
			}
		}
	} finally {
		running = false;
		update();
	}
}

/** Cerca i duplicati (stesso brano, stessa versione) e li rende disponibili alla Libreria. */
export async function computeDuplicates(tracks: { [k: string]: any }[]) {
	const a = api();
	if (!a || !tracks.length) return;
	try {
		const clean = JSON.parse(
			JSON.stringify(tracks, (k, v) =>
				k === "_search" || k === "_camelot" ? undefined : v
			)
		);
		background.duplicates = (await a.invoke("library:duplicates", clean)) || [];
		emitter.emit("library:duplicates", background.duplicates);
	} catch {
		// riprovato alla prossima scansione
	}
}

/** Cartella della musica scelta dall'utente, "" finché non ne sceglie una. */
export const libraryFolder = ref("");

export async function loadLibraryFolder(): Promise<string> {
	libraryFolder.value ||= (await api()?.invoke("library:getFolder")) || "";
	return libraryFolder.value;
}

/**
 * Chiede la cartella della musica e, se è cambiata, la scansiona. Usata dalla
 * prima apertura (Home e Libreria vuote) e dalle Impostazioni.
 */
export async function chooseLibraryFolder(): Promise<void> {
	const t = i18n.global.t;
	const folder: string | null = await api()?.invoke("library:selectFolder");
	if (!folder || folder === libraryFolder.value) return;
	await api()!.invoke("library:setFolder", folder);
	libraryFolder.value = folder;
	watchLibraryFolder(folder);
	libraryScan.running = true;
	toast(t("library.scanning"), "loading", false, "library-scan");
	try {
		const tracks = await refreshLibrary(folder, true);
		emitter.emit("library:changed", tracks);
		toast(
			t("library.scanDone", { count: tracks.length }),
			"done",
			true,
			"library-scan"
		);
	} catch (e) {
		if (isLibraryUnreachableError(e))
			toast(t("library.unreachable.toast"), "cloud_off", true, "library-scan");
		else
			toast(
				errorText(e) || t("library.scanError"),
				"error",
				true,
				"library-scan"
			);
	} finally {
		libraryScan.running = false;
	}
}

/** una scansione chiesta scegliendo la cartella è in corso */
export const libraryScan = reactive({ running: false });

/**
 * Aggiornamento automatico: l'app osserva la cartella della libreria e la
 * riscansiona da sola quando un brano viene aggiunto o rimosso; qui si
 * avvisano le viste ("library:changed") e si analizzano i brani nuovi.
 */
let listening = false;
export function watchLibraryFolder(folder: string) {
	const a = api();
	if (!a || !folder) return;
	listenLibraryEvents();
	a.invoke("library:watch", folder)
		.then((reachable: unknown) => {
			if (typeof reachable === "boolean") setReachability(folder, reachable);
		})
		.catch(() => undefined);
}

function listenLibraryEvents() {
	const a = api();
	if (!a || listening) return;
	listening = true;
	a.receive("library:changed", () => reloadLibraryViews());
	// playlist cambiate da un altro PC che usa la stessa cartella
	a.receive("playlists:changed", () => {
		loadPlaylists(true).catch(() => undefined);
	});
	a.receive(
		"library:reachability",
		({ folder, reachable }: { folder: string; reachable: boolean }) =>
			setReachability(folder, reachable)
	);
}

/**
 * Cartella della libreria non raggiungibile (disco di rete spento, rete
 * assente, unità scollegata): la libreria resta com'è e le viste mostrano un
 * avviso. L'app riprova da sola e, quando la cartella torna, riscansiona.
 */
export const libraryReach = reactive({ unreachable: false, folder: "" });

/** La scansione si è fermata perché la cartella non si raggiunge. */
export function isLibraryUnreachableError(e: unknown): boolean {
	const msg = e instanceof Error ? e.message : String(e ?? "");
	return msg.includes("LIBRARY_UNREACHABLE");
}

function setReachability(folder: string, reachable: boolean) {
	const was = libraryReach.unreachable;
	libraryReach.folder = folder;
	libraryReach.unreachable = !reachable;
	// stesso id del messaggio "Scansione…": se una scansione è in corso lo sostituisce
	if (!reachable && !was)
		toast(
			i18n.global.t("library.unreachable.toast"),
			"cloud_off",
			true,
			"library-scan"
		);
	if (reachable && was) {
		toast(
			i18n.global.t("library.unreachable.back"),
			"cloud_done",
			true,
			"library-reach"
		);
		void run();
	}
}

/** Rilegge i brani e aggiorna le viste aperte (Libreria, preferiti, duplicati). */
export async function reloadLibraryViews() {
	const a = api();
	const current = await loadLibraryFolder();
	if (!a || !current) return;
	try {
		const tracks: PendingTrack[] =
			(await a.invoke("library:getTracks", current)) || [];
		setFavoritesFrom(tracks as any);
		emitter.emit("library:changed", tracks);
		await computeDuplicates(tracks);
		enqueueAnalysis(tracks);
		enqueueQuality(tracks);
	} catch {
		// alla prossima modifica si riprova
	}
}

/**
 * Scansiona la cartella della libreria e aggiorna tutto cio' che dipende
 * dai brani (preferiti, duplicati, analisi BPM/tonalita', qualita'):
 * usata sia dalla pagina Libreria sia quando si cambia cartella.
 */
export async function refreshLibrary(
	folder: string,
	force = false
): Promise<any[]> {
	const a = api();
	if (!a || !folder) return [];
	await a.invoke("library:scan", folder, force);
	const tracks: any[] = (await a.invoke("library:getTracks", folder)) || [];
	setFavoritesFrom(tracks as any);
	await computeDuplicates(tracks);
	enqueueAnalysis(tracks);
	enqueueQuality(tracks);
	return tracks;
}

let started = false;

/** Chiamata una volta all'avvio dell'app. */
export async function startLibraryBackgroundAnalysis(delayMs = 4000) {
	const a = api();
	if (started || !a) return;
	started = true;
	// subito: una scansione della Libreria può accorgersi prima che la cartella manca
	listenLibraryEvents();
	await new Promise((r) => setTimeout(r, delayMs));
	try {
		const folder = await loadLibraryFolder();
		if (!folder) return;
		watchLibraryFolder(folder);
		const tracks: PendingTrack[] =
			(await a.invoke("library:getTracks", folder)) || [];
		setFavoritesFrom(tracks as any);
		await computeDuplicates(tracks);
		enqueueAnalysis(tracks);
		enqueueQuality(tracks);
	} catch {
		// la libreria non è ancora stata scansionata: nulla da fare
	}
}
