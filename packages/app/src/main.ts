import product from "../../../product.json";
import { setLanguage, text } from "./messages.js";
import { APP_ORIGIN, APP_SCHEME, Pages } from "./pages.js";
import { registerRx3Toolkit } from "./rx3-toolkit/index.js";
import { cleanEnv, findPython } from "./rx3-toolkit/python.js";
import {
	cleanTrackKey,
	copyLalalStem,
	findLalalStems,
} from "./lalal-import.js";
import {
	copyStem,
	missingSpace,
	planDrive,
	stemTarget,
} from "./drive-stems.js";
import { LinksUnsupported, syncLinks } from "./missing-stems.js";
import {
	scanLibrary,
	findDuplicates,
	setAsideDuplicates,
	getTracksFromDb,
	openLibraryDb,
	adoptMovedTracksInLibrary,
	closeLibraryDb,
	extractCover,
	COVER_ID_RE,
	exportPlaylist,
	exportRekordboxXml,
	safeFileName,
	saveCover,
	lalalSeparateTrack,
	lalalGetLimits,
	getStemPresence,
	listFolder,
	stemsDirFor,
	isFolderReachable,
	mergeShared,
	parseShared,
	emptyShared,
	newUid,
	SHARED_DIR,
	SHARED_FILE,
	SHARED_COVERS_DIR,
	type LibraryTrack,
	type StemRole,
	type StemPresence,
} from "rx3-library";
import {
	app,
	BrowserWindow,
	dialog,
	ipcMain,
	Menu,
	MenuItem,
	nativeImage,
	nativeTheme,
	net,
	protocol,
	shell,
	type NativeImage,
} from "electron";
import contextMenu from "electron-context-menu";
import fs from "fs";
import { fileURLToPath, pathToFileURL } from "node:url";
import { Readable } from "node:stream";
import { execFile } from "node:child_process";
import { platform } from "os";
import path, { join, basename } from "path";

// Gli schemi dell'app vanno registrati prima di "ready"
protocol.registerSchemesAsPrivileged([
	{
		// l'interfaccia e le schermate del toolkit
		scheme: APP_SCHEME,
		privileges: { standard: true, secure: true, supportFetchAPI: true },
	},
	{
		// le copertine dei brani
		scheme: "rx3-cover",
		privileges: {
			standard: true,
			secure: true,
			supportFetchAPI: true,
			corsEnabled: true,
		},
	},
	{
		// i brani della libreria e i loro stems
		scheme: "rx3-audio",
		privileges: {
			standard: true,
			secure: true,
			supportFetchAPI: true,
			corsEnabled: true,
			stream: true,
		},
	},
]);

const AUDIO_MIME: Record<string, string> = {
	".mp3": "audio/mpeg",
	".flac": "audio/flac",
	".m4a": "audio/mp4",
	".mp4": "audio/mp4",
	".aac": "audio/aac",
	".wav": "audio/wav",
	".ogg": "audio/ogg",
	".opus": "audio/ogg",
	".aif": "audio/aiff",
	".aiff": "audio/aiff",
	".wma": "audio/x-ms-wma",
};

/**
 * rx3-audio://track/<id>        -> il file del brano
 * rx3-audio://stem/<id>/<role>  -> lo stem separato (vocals/instrumental/drums)
 *                                     dalla cartella Stems, per il pre-ascolto
 */
async function serveLibraryAudio(request: Request): Promise<Response> {
	const url = new URL(request.url);
	const parts = url.pathname.replace(/^\/+/, "").split("/");
	const id = Number(parts[0]);
	if (!libraryDbPath || !Number.isInteger(id))
		return new Response(null, { status: 404 });
	const db = await openLibraryDb(libraryDbPath);
	const track = db.getTrackById(id);
	if (!track) return new Response(null, { status: 404 });

	let filePath = track.path;
	let ext = (track.ext || "").toLowerCase();
	if (url.hostname === "stem") {
		const role = parts[1];
		const stemsFolder = db.getSetting("stemsFolder");
		if (!stemsFolder || !["vocals", "instrumental", "drums"].includes(role))
			return new Response(null, { status: 404 });
		const dir = stemsDirFor(stemsFolder, trackKeyFromPath(track.path));
		const files = await fs.promises.readdir(dir).catch(() => [] as string[]);
		const file = files.find((f) => f.toLowerCase().includes(`[${role}]`));
		if (!file) return new Response(null, { status: 404 });
		filePath = join(dir, file);
		ext = path.extname(file).toLowerCase();
	}

	let size: number;
	try {
		size = (await fs.promises.stat(filePath)).size;
	} catch {
		return new Response(null, { status: 404 });
	}
	const type = AUDIO_MIME[ext] || "application/octet-stream";
	const range = request.headers.get("range");
	let start = 0;
	let end = size - 1;
	let status = 200;
	if (range) {
		const m = /bytes=(\d*)-(\d*)/.exec(range);
		if (m) {
			if (m[1]) start = Number(m[1]);
			if (m[2]) end = Math.min(Number(m[2]), size - 1);
			if (!m[1] && m[2]) {
				start = Math.max(0, size - Number(m[2]));
				end = size - 1;
			}
			if (start > end || start >= size) {
				return new Response(null, {
					status: 416,
					headers: { "Content-Range": `bytes */${size}` },
				});
			}
			status = 206;
		}
	}
	const stream = fs.createReadStream(filePath, { start, end });
	const headers: Record<string, string> = {
		// l'interfaccia legge l'audio con fetch per
		// il pre-ascolto degli stems e la waveform
		"Access-Control-Allow-Origin": "*",
		"Content-Type": type,
		"Content-Length": String(end - start + 1),
		"Accept-Ranges": "bytes",
	};
	if (status === 206)
		headers["Content-Range"] = `bytes ${start}-${end}/${size}`;
	return new Response(Readable.toWeb(stream) as unknown as ReadableStream, {
		status,
		headers,
	});
}

let win: BrowserWindow | null = null;
let libraryDbPath: string | null = null;
let libraryCoversFolder: string | null = null;

const windowStatePath = join(app.getPath("userData"), "window-state.json");

/** La cartella Musica del sistema: può mancare, e allora si parte da quella personale. */
function musicFolder(): string {
	try {
		return app.getPath("music");
	} catch {
		return app.getPath("home");
	}
}

function getWindowState() {
	try {
		const data = fs.readFileSync(windowStatePath, "utf-8");
		return JSON.parse(data);
	} catch {
		return { width: 1360, height: 860, isMaximized: false };
	}
}

function saveWindowState(win: BrowserWindow) {
	if (!win) return;
	const bounds = win.getNormalBounds();
	const isMaximized = win.isMaximized();
	fs.writeFileSync(windowStatePath, JSON.stringify({ ...bounds, isMaximized }));
}

async function main() {
	const state = getWindowState();
	const userData = app.getPath("userData");
	libraryDbPath = join(userData, "library.db");
	libraryCoversFolder = join(userData, "covers");
	stemsDb()
		.then((db) => {
			// cartella Missing Stems: osservata e allineata poco dopo l'avvio
			watchStemsFolder(db.getSetting("stemsFolder"));
			scheduleMissingStemsSync(8000);
		})
		.catch(() => undefined);

	win = new BrowserWindow({
		width: state.width || 1360,
		height: state.height || 860,
		x: state.x,
		y: state.y,
		useContentSize: true,
		autoHideMenuBar: true,
		icon: join(
			path.dirname(fileURLToPath(import.meta.url)),
			"..",
			platform() === "win32" ? "build/icon.ico" : "build/icon.png"
		),
		webPreferences: {
			preload: join(path.dirname(fileURLToPath(import.meta.url)), "preload.js"),
			contextIsolation: true,
			nodeIntegration: false,
		},
	});

	if (state.isMaximized) {
		win.maximize();
	}

	if (process.env.NODE_ENV === "development") {
		win.setMenu(null);

		const menu = new Menu();
		menu.append(
			new MenuItem({
				label: "DevTools",
				submenu: [
					{
						role: "reload",
						accelerator: "f5",
						click: () => {
							win.reload();
						},
					},
					{
						role: "toggleDevTools",
						accelerator: "f12",
						click: () => {
							win.webContents.toggleDevTools();
						},
					},
				],
			})
		);
		Menu.setApplicationMenu(menu);
	}

	// se l'interfaccia va in crash lo annotiamo e ricarichiamo la finestra
	win.webContents.on("render-process-gone", (_e, details) => {
		logAppError(
			`interfaccia chiusa: ${details.reason} (codice ${details.exitCode})`
		);
		if (details.reason !== "clean-exit")
			setTimeout(() => {
				if (win && !win.isDestroyed()) win.reload();
			}, 500);
	});
	win.on("unresponsive", () => logAppError("la finestra non risponde"));
	win.on("responsive", () => logAppError("la finestra risponde di nuovo"));

	// Open links in external browser
	win.webContents.setWindowOpenHandler(({ url }) => {
		if (/^https?:\/\//i.test(url)) shell.openExternal(url);
		return { action: "deny" };
	});

	win.webContents.on("did-fail-load", (_e, code, _desc, url, isMainFrame) => {
		if (isMainFrame && code !== -3 /* ERR_ABORTED */)
			logAppError(`impossibile caricare ${url} (${code})`);
	});
	win.webContents.on("did-finish-load", () => {
		// barra del titolo di sistema nel tema scelto nell'app (chiaro/scuro)
		win?.webContents
			.executeJavaScript(`localStorage.getItem("rx3-mode")`)
			.then((mode) => {
				if (mode === "light" || mode === "dark") nativeTheme.themeSource = mode;
			})
			.catch(() => {});
	});
	win.loadURL(`${APP_ORIGIN}/`);

	// il toolkit della mod non ha finito di salvare il lavoro sui campioni
	win.webContents.on("will-prevent-unload", (event) => {
		const choice = dialog.showMessageBoxSync(win!, {
			type: "warning",
			message: text("unsavedSamples"),
			detail: text("unsavedSamplesDetail"),
			buttons: [text("closeAnyway"), text("cancel")],
			defaultId: 1,
			cancelId: 1,
			noLink: true,
		});
		if (choice === 0) event.preventDefault();
	});

	win.on("close", (event) => {
		if (rx3Toolkit.holdClose(event)) return;
		saveWindowState(win!);
	});
}

app.on("ready", async () => {
	// Senza questo la barra di Windows può mostrare l'icona generica di Electron.
	// È lo stesso id che l'installer scrive nei collegamenti.
	if (platform() === "win32") app.setAppUserModelId(product.appId);

	libraryCoversFolder = join(app.getPath("userData"), "covers");

	protocol.handle(APP_SCHEME, (request) => pages.serve(request));

	// rx3-cover://covers/<sha1>.jpg  ->  <userData>/covers/<sha1>.jpg
	protocol.handle("rx3-cover", async (request) => {
		const id = decodeURIComponent(
			new URL(request.url).pathname.replace(/^\/+/, "")
		);
		if (!libraryCoversFolder || !COVER_ID_RE.test(id)) {
			return new Response(null, { status: 404 });
		}
		const res = await net.fetch(
			pathToFileURL(join(libraryCoversFolder, id)).toString()
		);
		// CORS aperto: l'interfaccia legge i pixel della copertina (canvas) per
		// ricavare il colore dell'header delle pagine.
		const headers = new Headers(res.headers);
		headers.set("Access-Control-Allow-Origin", "*");
		return new Response(res.body, { status: res.status, headers });
	});

	protocol.handle("rx3-audio", (request) =>
		serveLibraryAudio(request).catch(() => new Response(null, { status: 500 }))
	);

	main();

	contextMenu({
		showLookUpSelection: false,
		showSearchWithGoogle: false,
		showInspectElement: false,
	});

	// Only one istance per time
	app.on("activate", () => {
		if (BrowserWindow.getAllWindows().length === 0) {
			main();
		}
	});
});

/** Registro degli errori gravi dell'app: <userData>/errors.log */
function logAppError(message: string) {
	const line = `${new Date().toISOString()} ${message}\n`;
	console.error(`[${product.name}]`, message);
	try {
		fs.appendFileSync(join(app.getPath("userData"), "errors.log"), line);
	} catch {
		// ignorato
	}
}

app.on("child-process-gone", (_e, details) => {
	if (details.reason !== "clean-exit")
		logAppError(
			`processo ${details.type} chiuso: ${details.reason} (codice ${details.exitCode})`
		);
});

app.on("window-all-closed", () => {
	if (process.platform !== "darwin") {
		app.quit();
	}
});

// Barra del titolo di Windows/macOS nello stesso tema (chiaro/scuro) dell'app
ipcMain.on("app:setTheme", (_event, mode) => {
	if (mode === "light" || mode === "dark") nativeTheme.themeSource = mode;
});

ipcMain.handle("app:getVersion", () => app.getVersion());

ipcMain.on("app:setLanguage", (_event, locale) => setLanguage(String(locale)));

ipcMain.on("openStemsFolder", async () => {
	const db = await stemsDb();
	const stemsFolder = db.getSetting("stemsFolder");
	if (stemsFolder) shell.openPath(stemsFolder);
});

/** Le scansioni (manuali o automatiche) non si sovrappongono mai: scrivono nello stesso database. */
let scanChain: Promise<unknown> = Promise.resolve();
function queueScan<T>(job: () => Promise<T>): Promise<T> {
	const run = scanChain.then(job, job);
	scanChain = run.catch(() => undefined);
	return run;
}

const isUnreachableError = (e: unknown) =>
	(e as { code?: string } | null)?.code === "LIBRARY_UNREACHABLE";

ipcMain.handle("library:scan", async (event, folder: string, force = false) => {
	let tracks: LibraryTrack[];
	try {
		tracks = await queueScan(() =>
			scanLibrary(folder, {
				dbPath: libraryDbPath,
				coversFolder: libraryCoversFolder,
				force,
				onProgress: (p) => {
					if (!event.sender.isDestroyed())
						event.sender.send("library:scanProgress", p);
				},
			})
		);
	} catch (e) {
		if (!isUnreachableError(e)) throw e;
		markLibraryUnreachable(folder);
		// il messaggio arriva all'interfaccia, che lo riconosce
		throw new Error("LIBRARY_UNREACHABLE");
	}
	// Nessuna separazione/preparazione automatica degli stem dopo la scansione:
	// l'utente sceglie manualmente di quali brani fare gli stem dalla pagina Stems
	// cliccando sulle icone vocali/drums.
	scheduleMissingStemsSync();
	// prima che l'interfaccia rilegga i brani: così non rianalizza quelli già
	// analizzati da un altro PC sulla stessa cartella
	await runSharedSync();
	// l'interfaccia ricarica i dati con library:getTracks: evitiamo di serializzare tutto due volte
	return tracks.length;
});

/*
 * Aggiornamento automatico della libreria: la cartella è tenuta d'occhio e,
 * quando un file audio viene aggiunto, rimosso o rinominato, parte una
 * scansione (dopo 2,5 s di calma, così un file ancora in copia non viene letto
 * a metà). Al termine l'interfaccia riceve "library:changed" e ricarica.
 */
let libraryWatcher: fs.FSWatcher | null = null;
let watchedFolder = "";
let watchTimer: ReturnType<typeof setTimeout> | null = null;

function scheduleWatchScan(delay = 2500) {
	if (watchTimer) clearTimeout(watchTimer);
	watchTimer = setTimeout(() => {
		watchTimer = null;
		const folder = watchedFolder;
		if (!folder) return;
		queueScan(() =>
			scanLibrary(folder, {
				dbPath: libraryDbPath,
				coversFolder: libraryCoversFolder,
			})
		)
			.then(async (tracks) => {
				await runSharedSync();
				if (win && !win.isDestroyed())
					win.webContents.send("library:changed", tracks.length);
				scheduleMissingStemsSync();
			})
			.catch((e) => {
				if (isUnreachableError(e)) markLibraryUnreachable(folder);
				else console.error("[library] scansione automatica:", e);
			});
	}, delay);
}

function startLibraryWatcher(folder: string) {
	libraryWatcher?.close();
	libraryWatcher = null;
	try {
		libraryWatcher = fs.watch(folder, { recursive: true }, (_ev, name) => {
			if (!name) return;
			// un altro PC ha aggiornato i dati condivisi
			if (isSharedFileName(String(name))) {
				scheduleSharedSync(1500);
				return;
			}
			const ext = path.extname(String(name)).toLowerCase();
			if (AUDIO_MIME[ext]) scheduleWatchScan();
		});
		libraryWatcher.on("error", (e) => {
			console.error("[library] watch:", e);
			// di solito succede quando una cartella di rete si scollega
			isFolderReachable(folder).then((ok) => {
				if (!ok && folder === watchedFolder) markLibraryUnreachable(folder);
			});
		});
	} catch (e) {
		console.error("[library] impossibile osservare la cartella:", e);
	}
}

/*
 * Cartella della libreria non raggiungibile (disco di rete spento, rete
 * assente, unità scollegata): la libreria resta com'è, l'interfaccia riceve
 * "library:reachability" e mostra un avviso, e ogni 15 s si riprova. Appena
 * la cartella torna, riparte l'osservazione e una scansione.
 */
let libraryUnreachable = "";
let reachabilityTimer: ReturnType<typeof setInterval> | null = null;

function sendReachability(folder: string, reachable: boolean) {
	if (win && !win.isDestroyed())
		win.webContents.send("library:reachability", { folder, reachable });
}

function stopReachabilityRetry() {
	if (reachabilityTimer) clearInterval(reachabilityTimer);
	reachabilityTimer = null;
}

function markLibraryUnreachable(folder: string) {
	if (folder !== watchedFolder && watchedFolder) return;
	libraryWatcher?.close();
	libraryWatcher = null;
	if (libraryUnreachable !== folder) {
		libraryUnreachable = folder;
		sendReachability(folder, false);
	}
	if (reachabilityTimer) return;
	let checking = false;
	reachabilityTimer = setInterval(async () => {
		if (checking) return;
		checking = true;
		try {
			const target = libraryUnreachable;
			if (!target || !(await isFolderReachable(target))) return;
			if (target !== libraryUnreachable) return;
			stopReachabilityRetry();
			libraryUnreachable = "";
			startLibraryWatcher(target);
			sendReachability(target, true);
			scheduleWatchScan(500);
		} finally {
			checking = false;
		}
	}, 15000);
}

/** Restituisce se la cartella si raggiunge. */
ipcMain.handle("library:watch", async (_, folder: string) => {
	if (!folder) return false;
	if (folder === watchedFolder && libraryWatcher) return true;
	if (folder === watchedFolder && libraryUnreachable === folder) return false;
	watchedFolder = folder;
	const wasUnreachable = !!libraryUnreachable;
	stopReachabilityRetry();
	libraryUnreachable = "";
	if (!(await isFolderReachable(folder))) {
		markLibraryUnreachable(folder);
		return false;
	}
	if (wasUnreachable) sendReachability(folder, true);
	startLibraryWatcher(folder);
	// cambiamenti fatti mentre l'app era chiusa
	scheduleWatchScan(1000);
	return true;
});

/*
 * Dati condivisi con gli altri PC che usano la stessa cartella della libreria
 * (es. su un NAS): BPM/tonalità analizzati, punteggio qualità, preferiti e
 * playlist, in <libreria>/.rx3-toolkit/library.json (vedi
 * packages/library/src/shared.ts). Si sincronizza all'avvio, dopo ogni scansione, poco dopo
 * ogni modifica, quando un altro PC aggiorna il file e comunque ogni minuto.
 */
let sharedSyncChain: Promise<unknown> = Promise.resolve();
let sharedSyncTimer: ReturnType<typeof setTimeout> | null = null;
let sharedSyncFirstAsk = 0;
let initialSharedSync: Promise<unknown> | null = null;

const isSharedFileName = (name: string) =>
	name.replace(/\\/g, "/").toLowerCase() ===
	`${SHARED_DIR}/${SHARED_FILE}`.toLowerCase();

function scheduleSharedSync(delay = 3000) {
	const now = Date.now();
	if (sharedSyncTimer) clearTimeout(sharedSyncTimer);
	else sharedSyncFirstAsk = now;
	// mentre si analizzano molti brani di fila: comunque almeno ogni 30 s
	const wait = Math.max(0, Math.min(delay, sharedSyncFirstAsk + 30000 - now));
	sharedSyncTimer = setTimeout(() => {
		sharedSyncTimer = null;
		void runSharedSync();
	}, wait);
}

/** Una sincronizzazione alla volta; risolve quando è finita (anche se fallisce). */
function runSharedSync(): Promise<unknown> {
	const run = sharedSyncChain.then(syncSharedLibrary, syncSharedLibrary);
	sharedSyncChain = run.catch((e) =>
		console.error("[shared] sincronizzazione con gli altri PC:", e)
	);
	return sharedSyncChain;
}

const fileExists = (p: string) =>
	fs.promises.access(p).then(
		() => true,
		() => false
	);

async function syncSharedLibrary() {
	if (!libraryDbPath || !libraryCoversFolder) return;
	const library = await libraryFolder();
	if (!library || libraryUnreachable) return;
	if (!(await isFolderReachable(library))) return;

	const dir = join(library, SHARED_DIR);
	const file = join(dir, SHARED_FILE);
	const raw = await fs.promises
		.readFile(file, "utf-8")
		.catch((e: NodeJS.ErrnoException) => (e.code === "ENOENT" ? "" : null));
	if (raw === null) return; // non leggibile adesso: si riprova più tardi
	let shared = emptyShared();
	if (raw) {
		const parsed = parseShared(raw);
		if (!parsed) {
			// mai sovrascrivere un file che non si capisce (es. di una versione futura)
			console.error("[shared] file non valido, lasciato com'è:", file);
			return;
		}
		shared = parsed;
	}

	const db = await openLibraryDb(libraryDbPath);
	const res = mergeShared(
		{
			library,
			tracks: db.allTrackRecords(),
			playlists: db.playlistRecords(),
			tombstones: db.playlistTombstones(),
			newPlaylistId: () => db.newPlaylistId(),
			newUid,
		},
		shared
	);

	// copertine personalizzate delle playlist (stesso nome sha1 su tutti i PC)
	const coversDir = join(dir, SHARED_COVERS_DIR);
	for (const id of new Set(res.coversToShare)) {
		const dest = join(coversDir, id);
		if (!COVER_ID_RE.test(id) || (await fileExists(dest))) continue;
		await fs.promises.mkdir(coversDir, { recursive: true });
		await fs.promises
			.copyFile(join(libraryCoversFolder, id), dest)
			.catch(() => undefined);
	}
	for (const id of new Set(res.coversToFetch)) {
		const dest = join(libraryCoversFolder, id);
		if (!COVER_ID_RE.test(id) || (await fileExists(dest))) continue;
		await fs.promises.mkdir(libraryCoversFolder, { recursive: true });
		await fs.promises
			.copyFile(join(coversDir, id), dest)
			.catch(() => undefined);
	}

	if (res.sharedChanged) {
		await fs.promises.mkdir(dir, { recursive: true });
		// prima un file a parte, poi lo scambio: chi legge non trova mai un file a metà
		const tmp = join(dir, `${SHARED_FILE}.${process.pid}.tmp`);
		try {
			await fs.promises.writeFile(tmp, JSON.stringify(shared));
			await fs.promises.rename(tmp, file);
		} catch (e) {
			// es. il file è aperto in quel momento da un altro PC: si riprova alla prossima
			await fs.promises.rm(tmp, { force: true }).catch(() => undefined);
			throw e;
		}
	}
	if (res.localChanged) db.markChanged();
	if (win && !win.isDestroyed()) {
		if (res.tracksChanged) win.webContents.send("library:changed", -1);
		if (res.playlistsChanged) win.webContents.send("playlists:changed");
	}
}

// se le notifiche della cartella di rete non arrivano: comunque ogni minuto
setInterval(() => scheduleSharedSync(0), 60000);

ipcMain.handle("library:duplicates", async (_, tracks) => {
	return findDuplicates(tracks);
});

/** Sposta nella cartella "_Duplicates" i doppioni scelti, solo brani della libreria. */
ipcMain.handle(
	"library:moveDuplicates",
	async (_, folder: string, paths: string[]) => {
		const library = await libraryFolder();
		if (!libraryDbPath || !library || folder !== library)
			return { moved: 0, failed: paths.length };
		const db = await openLibraryDb(libraryDbPath);
		const known = paths.filter((path) => db.getTrackByPath(path));
		const { moved } = await setAsideDuplicates(
			library,
			known.map((path) => ({ path }))
		);
		return { moved, failed: paths.length - moved };
	}
);

ipcMain.handle("library:selectFolder", async () => {
	if (!win) return null;
	const result = await dialog.showOpenDialog(win, {
		title: text("libraryFolder"),
		defaultPath: (await libraryFolder()) || musicFolder(),
		properties: ["openDirectory", "createDirectory"],
	});
	return result.filePaths[0] ?? null;
});

/** La cartella della musica scelta dall'utente, "" finché non ne sceglie una. */
async function libraryFolder(): Promise<string> {
	if (!libraryDbPath) return "";
	return (await openLibraryDb(libraryDbPath)).getSetting("libraryFolder") || "";
}

ipcMain.handle("library:getFolder", libraryFolder);

ipcMain.handle("library:setFolder", async (_, folder: string) => {
	if (!folder || !libraryDbPath) return false;
	(await openLibraryDb(libraryDbPath)).setSetting("libraryFolder", folder);
	return true;
});

/** Toglie un brano dalla libreria: il file va nel cestino (si puo' ripristinare). */
ipcMain.handle("library:removeTrack", async (_, trackPath: string) => {
	if (!libraryDbPath || !trackPath) return false;
	const db = await openLibraryDb(libraryDbPath);
	// solo file della libreria, mai un percorso qualsiasi
	if (!db.getTrackByPath(trackPath)) return false;
	if (fs.existsSync(trackPath)) await shell.trashItem(trackPath);
	db.removeTrack(trackPath);
	scheduleSharedSync(1000);
	return true;
});

async function adoptMovedAtStart() {
	const library = await libraryFolder();
	if (!libraryDbPath || !library) return;
	try {
		const n = await adoptMovedTracksInLibrary(libraryDbPath, library);
		if (n)
			console.log(`[library] ${n} brani spostati hanno ripreso i loro dati`);
	} catch (e) {
		console.error("[library] brani spostati:", e);
	}
}

ipcMain.handle("library:getTracks", async (_, folder?: string) => {
	if (!libraryDbPath) return [];
	// la prima volta: prima i brani spostati (es. libreria passata sul NAS) e i
	// dati degli altri PC, poi i brani, così le analisi non ripartono per niente
	initialSharedSync ??= Promise.race([
		adoptMovedAtStart().then(runSharedSync),
		new Promise((r) => setTimeout(r, 10000)),
	]);
	await initialSharedSync;
	return await getTracksFromDb(libraryDbPath, folder || undefined);
});

// Analisi BPM/tonalità: l'interfaccia decodifica l'audio, qui leggiamo solo file già in libreria
ipcMain.handle("library:readAudio", async (_, trackPath: string) => {
	if (!libraryDbPath || !trackPath) return null;
	const db = await openLibraryDb(libraryDbPath);
	if (!db.getTrackByPath(trackPath)) return null;
	try {
		return await fs.promises.readFile(trackPath);
	} catch {
		return null;
	}
});

ipcMain.handle(
	"library:saveAnalysis",
	async (
		_,
		trackPath: string,
		result: { bpm?: number | null; key?: string | null; version: number }
	) => {
		if (!libraryDbPath || !trackPath) return false;
		const db = await openLibraryDb(libraryDbPath);
		scheduleSharedSync();
		return db.setAnalysis(trackPath, result);
	}
);

ipcMain.handle("library:extractCover", async (_, trackPath: string) => {
	if (!libraryCoversFolder) return null;
	return await extractCover(trackPath, libraryCoversFolder);
});

// Fallback se il protocollo rx3-cover:// non fosse disponibile: restituisce un data URL
ipcMain.handle("library:getCover", async (_, coverId: string) => {
	if (!libraryCoversFolder || !coverId || !COVER_ID_RE.test(coverId))
		return null;
	try {
		const { readFile } = await import("fs/promises");
		const data = await readFile(join(libraryCoversFolder, coverId));
		const mime = coverId.endsWith(".png")
			? "image/png"
			: coverId.endsWith(".webp")
				? "image/webp"
				: "image/jpeg";
		return `data:${mime};base64,${data.toString("base64")}`;
	} catch {
		return null;
	}
});

ipcMain.handle(
	"library:saveQuality",
	async (
		_,
		trackPath: string,
		result: { score: number; verdict: string; version: number }
	) => {
		if (!libraryDbPath || !trackPath) return false;
		const db = await openLibraryDb(libraryDbPath);
		scheduleSharedSync();
		return db.setQuality(trackPath, result);
	}
);

ipcMain.handle(
	"library:setFavorite",
	async (_, trackPath: string, favorite: boolean) => {
		if (!libraryDbPath) return false;
		const db = await openLibraryDb(libraryDbPath);
		scheduleSharedSync(1000);
		return db.setFavorite(trackPath, !!favorite);
	}
);

// ---------- playlist ----------

async function playlistDb() {
	if (!libraryDbPath) throw new Error("Libreria non inizializzata");
	return await openLibraryDb(libraryDbPath);
}

/** Per le operazioni che cambiano le playlist: vanno anche agli altri PC. */
async function changedPlaylistDb() {
	scheduleSharedSync(1000);
	return playlistDb();
}

ipcMain.handle("playlists:list", async () =>
	(await playlistDb()).listPlaylists()
);

ipcMain.handle(
	"playlists:create",
	async (_, name: string, paths: string[] = []) =>
		(await changedPlaylistDb()).createPlaylist(name, paths)
);

ipcMain.handle("playlists:rename", async (_, id: number, name: string) =>
	(await changedPlaylistDb()).updatePlaylist(id, { name })
);

ipcMain.handle("playlists:setTracks", async (_, id: number, paths: string[]) =>
	(await changedPlaylistDb()).updatePlaylist(id, { paths })
);

ipcMain.handle(
	"playlists:addTracks",
	async (_, id: number, paths: string[]) => {
		const db = await changedPlaylistDb();
		const pl = db.getPlaylist(id);
		if (!pl) return undefined;
		return db.updatePlaylist(id, { paths: [...pl.paths, ...paths] });
	}
);

ipcMain.handle("playlists:delete", async (_, id: number) =>
	(await changedPlaylistDb()).deletePlaylist(id)
);

// Copertina personalizzata della playlist: l'utente sceglie un'immagine dal disco,
// viene salvata nella stessa cartella delle copertine dei brani (dedup per sha1).
ipcMain.handle("playlists:setCover", async (_, id: number) => {
	const db = await playlistDb();
	if (!db.getPlaylist(id)) return undefined;
	if (!win || !libraryCoversFolder) return undefined;
	const result = await dialog.showOpenDialog(win, {
		title: text("playlistCover"),
		filters: [
			{ name: text("images"), extensions: ["jpg", "jpeg", "png", "webp"] },
		],
		properties: ["openFile"],
	});
	const filePath = result.filePaths[0];
	if (!filePath) return undefined;
	const data = fs.readFileSync(filePath);
	const mime = /\.png$/i.test(filePath)
		? "image/png"
		: /\.webp$/i.test(filePath)
			? "image/webp"
			: "image/jpeg";
	const coverId = await saveCover(data, mime, libraryCoversFolder);
	scheduleSharedSync(1000);
	return db.updatePlaylist(id, { cover_id: coverId });
});

// Foto di un artista scelta dall'utente: l'interfaccia
// manda i byte dell'immagine scelta, salvata come le copertine (nome = sha1).
ipcMain.handle(
	"artists:savePhoto",
	async (_, data: Uint8Array, mime?: string) => {
		if (!libraryCoversFolder || !(data instanceof Uint8Array)) return null;
		if (data.byteLength > 20 * 1024 * 1024) return null;
		const type = ["image/png", "image/webp"].includes(mime || "")
			? mime
			: "image/jpeg";
		return saveCover(data, type, libraryCoversFolder);
	}
);

ipcMain.handle("playlists:clearCover", async (_, id: number) =>
	(await changedPlaylistDb()).updatePlaylist(id, { cover_id: "" })
);

ipcMain.handle(
	"playlists:getFolder",
	async () => (await playlistDb()).getSetting("playlistFolder") || null
);

ipcMain.handle("playlists:selectFolder", async () => {
	if (!win) return null;
	const db = await playlistDb();
	const result = await dialog.showOpenDialog(win, {
		title: text("playlistFolder"),
		defaultPath: db.getSetting("playlistFolder") || undefined,
		properties: ["openDirectory", "createDirectory"],
	});
	const folder = result.filePaths[0];
	if (folder) db.setSetting("playlistFolder", folder);
	return folder || null;
});

ipcMain.handle("playlists:export", async (_, id: number) => {
	const db = await playlistDb();
	const pl = db.getPlaylist(id);
	const root = db.getSetting("playlistFolder");
	if (!pl) throw new Error(text("playlistMissing"));
	if (!root) throw new Error(text("noPlaylistFolder"));
	const tracks = pl.paths.map((p) => {
		const tr = db.getTrackByPath(p);
		return {
			path: p,
			artist: tr?.artist,
			title: tr?.title,
			duration: tr?.duration,
		};
	});
	// i file della volta precedente vanno ripuliti solo se si esporta nella stessa cartella
	const folder = join(root, safeFileName(pl.name, "Playlist"));
	const previous = pl.exported?.folder === folder ? pl.exported.files : [];
	const result = await exportPlaylist(pl.name, tracks, root, previous);
	db.updatePlaylist(id, {
		exported: {
			folder: result.folder,
			files: result.files,
			at: Date.now() / 1000,
		},
	});
	return result;
});

// Tutte le playlist in <cartella playlist>/rekordbox.xml, con BPM e tonalità.
// I brani restano dove sono (niente copie): il file punta ai percorsi della libreria.
ipcMain.handle("playlists:exportRekordbox", async () => {
	const db = await playlistDb();
	const root = db.getSetting("playlistFolder");
	if (!root) throw new Error(text("noPlaylistFolder"));
	const playlists = db.listPlaylists().map((pl) => ({
		name: pl.name,
		tracks: pl.paths.map((p) => {
			const tr = db.getTrackByPath(p);
			return {
				path: p,
				title: tr?.title,
				artist: tr?.artist,
				album: tr?.album,
				genre: tr?.genre,
				year: tr?.year,
				duration: tr?.duration,
				bitrate: tr?.bitrate,
				sample_rate: tr?.sample_rate,
				size: tr?.size,
				// i tag hanno la precedenza sui valori rilevati, come nella Libreria
				bpm: tr?.bpm || tr?.bpm_detected,
				key: tr?.musical_key || tr?.key_detected || tr?.camelot,
				added_at: tr?.added_at,
			};
		}),
	}));
	return exportRekordboxXml(playlists, join(root, "rekordbox.xml"), {
		name: product.name,
		version: app.getVersion(),
	});
});

ipcMain.handle("playlists:openFolder", async (_, folder: string) => {
	if (folder) await shell.openPath(folder);
});

ipcMain.handle("library:openInFolder", async (_, trackPath: string) => {
	if (trackPath) shell.showItemInFolder(trackPath);
});

// ---------- stems (LALAL.AI + mod RX3) ----------
//
// Gli stems separati diventano un file .rx3stem (formato RX3PKG2 della mod) con
// la voce sempre, e la batteria quando c'è. La strumentale la ricostruisce la
// console e il basso resta lì dentro. La preparazione usa il toolkit compreso
// in resources/rx3-mods, ffmpeg (compreso nell'app) e il Python del computer.

/**
 * File in resources/: nell'app installata sono accanto all'asar
 * (process.resourcesPath, vedi extraResource in forge.config.js), in
 * sviluppo nella cartella resources di questo pacchetto.
 */
function resourceFile(...parts: string[]): string {
	return app.isPackaged
		? join(process.resourcesPath, ...parts)
		: join(
				path.dirname(fileURLToPath(import.meta.url)),
				"..",
				"resources",
				...parts
			);
}

/**
 * ffmpeg e' incluso nell'app (pacchetto ffmpeg-static): lo script Python lo
 * usa sempre da qui, non deve essere installato a parte dall'utente.
 * Nell'app installata il binario e' in resources/ (fuori dall'asar: un
 * processo esterno non puo' leggere dentro l'archivio), in sviluppo lo da'
 * il pacchetto ffmpeg-static.
 */
function bundledFfmpegPath(): string | null {
	if (app.isPackaged) {
		const bin = resourceFile(platform() === "win32" ? "ffmpeg.exe" : "ffmpeg");
		return fs.existsSync(bin) ? bin : null;
	}
	try {
		// eslint-disable-next-line @typescript-eslint/no-require-imports
		return (require("ffmpeg-static") as string) || null;
	} catch {
		return null;
	}
}

/**
 * Converte un file audio con ffmpeg nel formato indicato dall'estensione
 * di destinazione. Se i formati coincidono copia senza ricodificare.
 * Elimina il file sorgente dopo la conversione.
 */
async function convertStemToFormat(
	srcPath: string,
	destExt: string
): Promise<string> {
	const srcExt = path.extname(srcPath).toLowerCase();
	const destPath = srcPath.slice(0, -srcExt.length) + destExt.toLowerCase();
	if (srcExt === destExt.toLowerCase()) return srcPath;
	const ffmpeg = bundledFfmpegPath();
	if (!ffmpeg) {
		await fs.promises.rename(srcPath, destPath);
		return destPath;
	}
	await new Promise<void>((resolve, reject) => {
		execFile(ffmpeg, ["-y", "-i", srcPath, destPath], (err) =>
			err ? reject(err) : resolve()
		);
	});
	await fs.promises.unlink(srcPath);
	return destPath;
}

/**
 * Prepara il .rx3stem di un brano dai suoi stems (resources/rx3-bridge/
 * rx3stem.py, che usa il codice del toolkit): allineati al brano come lo
 * decodifica la console, e pubblicati solo se completi.
 */
async function buildRx3Stem(
	output: string,
	source: string,
	stems: { vocals: string; drums?: string }
): Promise<void> {
	const python = await findPython();
	if (!python) throw new Error(text("pythonMissing"));
	const args = [
		"-I",
		"-B",
		resourceFile("rx3-bridge", "rx3stem.py"),
		resourceFile("rx3-mods"),
		bundledFfmpegPath() ?? "ffmpeg",
		output,
		"--source",
		source,
		...Object.entries(stems).flatMap(([role, file]) =>
			file ? ["--role", `${role}=${file}`] : []
		),
	];
	await new Promise<void>((resolve, reject) => {
		execFile(
			python.path,
			args,
			{ env: cleanEnv(), windowsHide: true },
			(error, _stdout, stderr) => {
				if (!error) return resolve();
				// di un errore di Python interessa l'ultima riga
				reject(new Error(stderr.trim().split("\n").pop() || error.message));
			}
		);
	});
}

/**
 * Cartella dove vengono preparati in anticipo i .rx3stem: quella scelta
 * dall'utente in Impostazioni → Stems Path → "Local stems folder
 * (rx3stems)", se configurata; altrimenti una cartella nell'area dati
 * dell'app (comportamento di prima, finche' l'utente non la imposta).
 */
function preparedStemsDir(
	trackKey: string,
	rx3StemsFolder?: string | null
): string {
	const base = rx3StemsFolder || join(app.getPath("userData"), "rx3stems");
	return join(base, trackKey);
}

/**
 * Chiave usata per riconoscere i file stems/rx3stem di un brano: il nome del
 * file del brano senza estensione ("Artista - Titolo"), la stessa
 * convenzione usata anche quando gli stems vengono scaricati a mano da
 * LALAL.AI. Non e' l'id interno del database: cosi' la cartella si
 * riconosce a colpo d'occhio e combacia con l'organizzazione che l'utente
 * usa gia' sul disco.
 *
 * Rekordbox tronca i titoli lunghi a 44 caratteri quando esporta su USB, e
 * spesso il taglio cade a meta' di uno spazio: il nome del file in libreria
 * puo' quindi finire con uno spazio (o un punto) finale. Una cartella creata
 * da Node con quel nome perde pero' lo spazio finale (Windows non lo
 * mantiene nelle cartelle create dalle API normali), mentre lo script Python
 * che genera il .rx3stem continuava a cercarla CON lo spazio: la vedeva come
 * "non esistente" e finiva per scrivere lo stem come file sciolto, senza
 * estensione, nella cartella madre invece che dentro la sua. Per questo la
 * chiave si pulisce qui, una volta per tutte, sia per la cartella Stems
 * (dove si cerca il vocal) sia per rx3stems (dove si scrive il risultato):
 * le poche cartelle reali che avevano lo spazio finale sono state rinominate
 * di conseguenza (vedi il commit che introduce questa modifica).
 */
function trackKeyFromPath(trackPath: string): string {
	const base = path.basename(trackPath, path.extname(trackPath));
	// Rimuove il prefisso numerico aggiunto ai brani degli album (es. "01 - ", "02 - ")
	// in modo che le cartelle stems usino solo il titolo, indipendentemente dall'ordine in album.
	return cleanTrackKey(base) || "track";
}

/**
 * Diventa true dopo la prima scansione+preparazione completa degli stems in
 * questa sessione dell'app (sia quella in background all'apertura/rescan
 * della libreria, sia quella automatica alla prima apertura della pagina
 * Stems - vedi stems:scanAndPrepare). Serve a evitare di rifare tutta la
 * scansione ogni singola volta che si naviga sulla pagina Stems: una volta
 * fatta in questa sessione, le riaperture della pagina si limitano a
 * rileggere lo stato (veloce, vedi listFolder) senza rilanciare tutto il
 * ciclo di preparazione. Il pulsante manuale "Separa tutti" bypassa sempre
 * questo controllo, per poter forzare un ricontrollo quando serve davvero.
 */
let autoPrepareDoneThisRun = false;

/**
 * Esegue fn su ogni elemento con al massimo "concurrency" chiamate in volo
 * insieme, invece che una alla volta: per operazioni dominate dalla latenza
 * del disco (stat/readdir su migliaia di cartelle) riduce di molto il tempo
 * totale senza cambiare cosa viene fatto.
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

async function stemsDb() {
	return playlistDb();
}

ipcMain.handle("stems:getSettings", async () => {
	const db = await stemsDb();
	return {
		stemsFolder: db.getSetting("stemsFolder") || null,
		rx3StemsFolder: db.getSetting("rx3StemsFolder") || null,
		lalalImportFolder: db.getSetting("lalalImportFolder") || null,
		usbPath: db.getSetting("usbPath") || null,
		engine: await stemEngine(),
		lalalApiKey: db.getSetting("lalalApiKey") || null,
	};
});

ipcMain.handle("stems:setApiKey", async (_, apiKey: string) => {
	const db = await stemsDb();
	db.setSetting("lalalApiKey", apiKey || undefined);
	return true;
});

/** Con che cosa si separano i brani: questo computer (di base) o LALAL.AI. */
async function stemEngine(): Promise<"lalal" | "local"> {
	const db = await stemsDb();
	return db.getSetting("stemsEngine") === "lalal" ? "lalal" : "local";
}

ipcMain.handle("stems:setEngine", async (_, engine: string) => {
	const db = await stemsDb();
	db.setSetting("stemsEngine", engine === "lalal" ? "lalal" : undefined);
	return stemEngine();
});

ipcMain.handle("stems:selectFolder", async () => {
	if (!win) return null;
	const db = await stemsDb();
	const result = await dialog.showOpenDialog(win, {
		title: text("stemsFolder"),
		defaultPath: db.getSetting("stemsFolder") || undefined,
		properties: ["openDirectory", "createDirectory"],
	});
	const folder = result.filePaths[0];
	if (folder) {
		db.setSetting("stemsFolder", folder);
		watchStemsFolder(folder);
		scheduleMissingStemsSync(500);
		void checkStemsReachability();
	}
	return folder || null;
});

ipcMain.handle("stems:selectRx3StemsFolder", async () => {
	if (!win) return null;
	const db = await stemsDb();
	const result = await dialog.showOpenDialog(win, {
		title: text("rx3StemsFolder"),
		defaultPath: db.getSetting("rx3StemsFolder") || undefined,
		properties: ["openDirectory", "createDirectory"],
	});
	const folder = result.filePaths[0];
	if (folder) {
		db.setSetting("rx3StemsFolder", folder);
		void checkStemsReachability();
	}
	return folder || null;
});

ipcMain.handle("stems:selectLalalImportFolder", async () => {
	if (!win) return null;
	const db = await stemsDb();
	const result = await dialog.showOpenDialog(win, {
		title: text("lalalFolder"),
		defaultPath: db.getSetting("lalalImportFolder") || undefined,
		properties: ["openDirectory", "createDirectory"],
	});
	const folder = result.filePaths[0];
	if (folder) db.setSetting("lalalImportFolder", folder);
	return folder || null;
});

/**
 * Porta nella cartella Stems gli stems fatti con l'app LALAL.AI, solo per i
 * brani della libreria, e ne prepara subito il .rx3stem: senza quello i brani
 * restano senza icona e non si possono esportare sulla USB. Quello che c'è già
 * non si tocca, quindi si può rilanciare quando si vuole.
 */
async function importLalalStems() {
	const db = await stemsDb();
	const importFolder = db.getSetting("lalalImportFolder");
	const stemsFolder = db.getSetting("stemsFolder");
	const rx3StemsFolder = db.getSetting("rx3StemsFolder");
	const result = {
		imported: 0,
		already: 0,
		unknown: 0,
		errors: [] as string[],
	};
	if (!importFolder) return { ...result, problem: "importFolder" };
	if (!stemsFolder || (await unreachableStemsFolders()).length)
		return { ...result, problem: "stemsFolder" };

	const progress = (phase: "copy" | "prepare", done: number, total: number) => {
		if (win && !win.isDestroyed())
			win.webContents.send("stems:importProgress", { phase, done, total });
	};

	// il database ricorda anche le librerie usate prima: conta quella di adesso
	const library = await libraryFolder();
	const all = db.getAllTracks();
	const inUse = all.filter((t) => library && isInsideFolder(t.path, library));
	const sources = new Map(
		(inUse.length ? inUse : all).map((t) => [trackKeyFromPath(t.path), t.path])
	);

	let found: Awaited<ReturnType<typeof findLalalStems>>;
	try {
		found = await findLalalStems(importFolder, sources.keys());
	} catch {
		return { ...result, problem: "importFolder" };
	}
	result.unknown = found.unknown.length;

	for (const [i, stem] of found.stems.entries()) {
		progress("copy", i, found.stems.length);
		try {
			const copied = await copyLalalStem(
				stem,
				stemsDirFor(stemsFolder, stem.key)
			);
			if (copied) result.imported++;
			else result.already++;
		} catch (e) {
			result.errors.push(`${basename(stem.file)}: ${(e as Error).message}`);
		}
	}

	const keys = [...new Set(found.stems.map((stem) => stem.key))];
	let prepared = 0;
	await mapWithConcurrency(keys, 3, async (key) => {
		progress("prepare", prepared, keys.length);
		try {
			await prepareOne(
				key,
				sources.get(key)!,
				stemsDirFor(stemsFolder, key),
				rx3StemsFolder
			);
		} catch (e) {
			console.error(`[stems] preparazione .rx3stem fallita per "${key}":`, e);
			result.errors.push(`${key}: ${(e as Error).message}`);
		}
		prepared++;
	});
	await savePrepareCacheIfDirty();
	return result;
}

/** una sola importazione alla volta: chi la richiede intanto aspetta la stessa */
let lalalImportRunning: ReturnType<typeof importLalalStems> | null = null;
ipcMain.handle("stems:importFromLalal", () => {
	lalalImportRunning ??= importLalalStems().finally(() => {
		lalalImportRunning = null;
	});
	return lalalImportRunning;
});

/**
 * True se il brano ha gia' il suo .rx3stem pronto (cartella preparedStemsDir).
 * Avere il .rx3stem implica avere anche il vocal audio separato: e' lui che
 * serve per generarlo (vedi prepareOne), quindi e' un controllo piu' severo
 * e piu' significativo del solo "esiste un file audio separato".
 */
async function rx3StemFileExists(
	trackKey: string,
	rx3StemsFolder?: string | null
): Promise<boolean> {
	const dir = preparedStemsDir(trackKey, rx3StemsFolder);
	const files = await listFolder(dir);
	return files.some((f) => f.toLowerCase().endsWith(".rx3stem"));
}

ipcMain.handle("stems:getPresence", async (_, trackIds: number[]) => {
	// cartelle scollegate: l'interfaccia tiene le icone che ha
	if ((await unreachableStemsFolders()).length) return null;
	const db = await stemsDb();
	const stemsFolder = db.getSetting("stemsFolder");
	const rx3StemsFolder = db.getSetting("rx3StemsFolder");
	const byId = new Map(db.getAllTracks().map((t) => [t.id, t]));
	const refs = trackIds
		.map((id) => {
			const track = byId.get(id);
			if (!track) return null;
			return { id, key: trackKeyFromPath(track.path) };
		})
		.filter((r): r is { id: number; key: string } => r != null);
	const presence = await getStemPresence(stemsFolder, refs);
	// Vocal/instrumental: l'icona deve riflettere il file .rx3stem gia'
	// pronto (quello che serve davvero per la console), non il solo audio
	// separato. L'icona dei drums resta invece legata al solo audio
	// separato (presenza nella cartella Stems): e' il .rx3stem del vocal a
	// dire se il pacchetto e' pronto, drums incluso quando c'e'.
	await Promise.all(
		refs.map(async ({ id, key }) => {
			if (!presence[id]) return;
			const hasRx3 = await rx3StemFileExists(key, rx3StemsFolder);
			presence[id].vocals = hasRx3;
			presence[id].instrumental = hasRx3;
		})
	);
	return presence;
});

/**
 * Minuti di separazione rimanenti sull'account LALAL.AI configurato, per
 * mostrare un avviso prima di consumarne lanciando una separazione.
 */
ipcMain.handle("stems:getLalalLimits", async () => {
	const db = await stemsDb();
	const apiKey = db.getSetting("lalalApiKey");
	if (!apiKey) throw new Error(text("noApiKey"));
	return lalalGetLimits(apiKey);
});

/**
 * Separa i ruoli richiesti per un brano (saltando quelli già separati, per
 * non sprecare minuti LALAL.AI), poi prepara subito il .rx3stem del vocal
 * se è tra i ruoli appena ottenuti. Condivisa dal pulsante manuale "Separa"
 * e dall'estrazione automatica del vocal sui FLAC appena importati.
 */
async function separateTrackRoles(
	trackId: number,
	trackPath: string,
	roles: readonly ("vocals" | "drums")[],
	onProgress?: (role: StemRole, percent: number) => void
): Promise<StemPresence & { rx3StemError?: string; cancelled?: boolean }> {
	const db = await stemsDb();
	const engine = await stemEngine();
	const apiKey = db.getSetting("lalalApiKey");
	const stemsFolder = db.getSetting("stemsFolder");
	if (engine === "lalal" && !apiKey) throw new Error(text("noApiKey"));
	if (!stemsFolder) throw new Error(text("noStemsFolder"));
	// prima di consumare minuti LALAL.AI: il risultato deve potersi salvare
	await assertStemsFoldersReachable();
	const trackKey = trackKeyFromPath(trackPath);
	const outDir = stemsDirFor(stemsFolder, trackKey);

	// Notifica al renderer l'avvio della creazione di ogni ruolo, così la
	// barra degli stems a destra può mostrare il progresso degli stem.
	const track = db.getAllTracks().find((t) => t.id === trackId);
	const coverUrl = track?.cover_id
		? `rx3-cover://covers/${track.cover_id}`
		: "";
	// L'instrumental è un sottoprodotto della separazione vocals: lo mostriamo
	// in coda insieme a vocals così l'utente vede entrambi avanzare.
	const announcedRoles =
		roles.includes("vocals") &&
		!(roles as readonly StemRole[]).includes("instrumental")
			? [...roles, "instrumental" as const]
			: roles;

	const announce = (channel: string, details: object = {}) => {
		if (!win || win.isDestroyed()) return;
		for (const role of announcedRoles)
			win.webContents.send(channel, { trackId, role, ...details });
	};
	announce("stems:createStart", {
		title: track?.title ?? "",
		artist: track?.artist ?? "",
		cover: coverUrl,
		stemsFolder: stemsFolder ?? "",
		engine,
	});

	const progress = (role: StemRole, percent: number) => {
		onProgress?.(role, percent);
		// Specula il progresso vocals su instrumental (arrivano insieme).
		if (role === "vocals") onProgress?.("instrumental", percent);
	};
	let result: StemPresence | null;
	try {
		if (engine === "local") {
			result = await separateHere(
				trackId,
				trackKey,
				trackPath,
				stemsFolder,
				roles,
				progress
			);
		} else {
			const before = await fs.promises
				.readdir(outDir)
				.catch(() => [] as string[]);
			result = await lalalSeparateTrack(
				apiKey!,
				trackKey,
				trackPath,
				outDir,
				roles,
				progress
			);
			// Converte i file appena scaricati nel formato del file originale (es.
			// FLAC se l'originale è FLAC). Quelli che c'erano già restano com'erano.
			const targetExt = path.extname(trackPath).toLowerCase();
			for (const f of await fs.promises.readdir(outDir)) {
				const fExt = path.extname(f).toLowerCase();
				if (
					!before.includes(f) &&
					[".wav", ".flac", ".aiff", ".mp3"].includes(fExt) &&
					fExt !== targetExt
				) {
					await convertStemToFormat(path.join(outDir, f), targetExt).catch(
						() => {}
					);
				}
			}
		}
	} catch (e) {
		// non riuscita: la barra degli stems non deve restare in attesa
		announce("stems:createEnd");
		throw e;
	}
	if (!result) {
		announce("stems:createEnd");
		return {
			vocals: false,
			instrumental: false,
			drums: false,
			cancelled: true,
		};
	}

	// Segna entrambi a 100% al termine.
	for (const role of announcedRoles) {
		onProgress?.(role, 100);
	}
	let rx3StemError: string | undefined;
	if (result.vocals) {
		// Il vocal e' pronto (appena separato o gia' presente): prepariamo
		// subito anche il suo .rx3stem, cosi' l'esportazione sulla USB resta
		// una semplice copia. Aspettiamo il risultato (non piu' "fire and
		// forget": un errore qui passava inosservato, con l'audio del vocal
		// separato correttamente ma nessun .rx3stem creato e nessun avviso
		// all'utente) e, se fallisce, lo segnaliamo al chiamante invece di
		// inghiottirlo in silenzio - l'audio separato resta comunque valido,
		// quindi non e' un fallimento dell'intera separazione.
		try {
			await prepareOne(
				trackKey,
				trackPath,
				outDir,
				db.getSetting("rx3StemsFolder")
			);
		} catch (e) {
			rx3StemError = e instanceof Error ? e.message : String(e);
			console.error(
				`[stems] preparazione .rx3stem fallita per "${trackKey}":`,
				e
			);
		}
	}
	return rx3StemError ? { ...result, rx3StemError } : result;
}

/**
 * Separa sul computer, con il motore del toolkit RX3 (rx3-toolkit/local-stems):
 * file FLAC, qualunque sia il formato del brano. I ruoli gia' presenti non si
 * rifanno. null se l'utente ha annullato.
 */
async function separateHere(
	trackId: number,
	trackKey: string,
	trackPath: string,
	stemsFolder: string,
	roles: readonly ("vocals" | "drums")[],
	onProgress: (role: StemRole, percent: number) => void
): Promise<StemPresence | null> {
	const folder = stemsDirFor(stemsFolder, trackKey);
	const present = await fs.promises.readdir(folder).catch(() => [] as string[]);
	for (const role of roles) {
		if (present.some((f) => f.toLowerCase().includes(`[${role}]`))) continue;
		const done = await rx3Toolkit.stems.separate(
			{
				id: `${trackId}:${role}`,
				source: trackPath,
				folder,
				name: trackKey,
				role,
			},
			(percent) => onProgress(role, percent)
		);
		if (!done) return null;
	}
	const ref = { id: trackId, key: trackKey };
	return (await getStemPresence(stemsFolder, [ref]))[trackId];
}

/** La strumentale nasce insieme alla voce: annullarla ferma tutte e due. */
ipcMain.handle("stems:localCancel", (_, trackId: number, role: StemRole) =>
	rx3Toolkit.stems.cancel(
		`${trackId}:${role === "instrumental" ? "vocals" : role}`
	)
);

ipcMain.handle(
	"stems:create",
	async (event, trackId: number, trackPath: string) => {
		return separateTrackRoles(
			trackId,
			trackPath,
			["vocals", "drums"],
			(role, percent) => {
				event.sender.send("stems:createProgress", { trackId, role, percent });
			}
		);
	}
);

/**
 * Separa un solo ruolo, per il click sull'icona grigia dello stem nella
 * pagina Stems. "instrumental" non e' mai un file separato (vedi sopra):
 * cliccando la sua icona si separa il vocal, dal quale viene ricavata.
 */
ipcMain.handle(
	"stems:createRole",
	async (event, trackId: number, trackPath: string, role: StemRole) => {
		const apiRole = (role === "instrumental" ? "vocals" : role) as
			| "vocals"
			| "drums";
		return separateTrackRoles(trackId, trackPath, [apiRole], (r, percent) => {
			event.sender.send("stems:createProgress", { trackId, role: r, percent });
			// L'instrumental viene scaricato insieme al vocal: aggiorna anche lui.
			if (r === "vocals")
				event.sender.send("stems:createProgress", {
					trackId,
					role: "instrumental",
					percent,
				});
		});
	}
);

/**
 * Cache persistente (su disco, sopravvive al riavvio dell'app) dei brani
 * gia' verificati come "rx3stem pronto e aggiornato": per quelli gia'
 * confermati buoni l'ultima volta bastano l'elenco dei file nella cartella
 * Stems e uno stat() dei file gia' noti. Si
 * auto-corregge da sola: se un file e' stato spostato/rinominato/cancellato
 * lo stat fallisce o il mtime non combacia piu', e si ricade sul controllo
 * completo (che poi aggiorna la cache).
 */
interface PrepareCacheEntry {
	vocalPath: string;
	vocalMtimeMs: number;
	// Presente solo se l'ultimo pacchetto generato includeva anche i drums.
	drumsPath?: string;
	drumsMtimeMs?: number;
	rx3Path: string;
	rx3MtimeMs: number;
}
let prepareCache: Record<string, PrepareCacheEntry> | null = null;
let prepareCacheDirty = false;
function prepareCachePath(): string {
	return join(app.getPath("userData"), "rx3-prepare-cache.json");
}

/**
 * Stato persistente dell'ultima scansione completa degli stem (all'avvio
 * dell'app o alla prima apertura della pagina Stems). Serve a evitare di
 * rilanciare scanAndPrepareAll su tutta la libreria a ogni riavvio: se il
 * numero di tracce e la mtime della cartella Stems non sono cambiati,
 * significa che nessun brano nuovo e' apparso e non c'e' nulla da (ri)preparare.
 */
const stemsScanStatePath = join(
	app.getPath("userData"),
	"stems-scan-state.json"
);
interface StemsScanState {
	trackCount: number;
	stemsFolderMtimeMs: number;
	scannedAt: number;
}
async function loadStemsScanState(): Promise<StemsScanState | null> {
	try {
		return JSON.parse(await fs.promises.readFile(stemsScanStatePath, "utf8"));
	} catch {
		return null;
	}
}
async function saveStemsScanState(state: StemsScanState): Promise<void> {
	await fs.promises
		.writeFile(stemsScanStatePath, JSON.stringify(state), "utf8")
		.catch(() => {});
}
async function loadPrepareCache(): Promise<Record<string, PrepareCacheEntry>> {
	if (prepareCache) return prepareCache;
	try {
		prepareCache = JSON.parse(
			await fs.promises.readFile(prepareCachePath(), "utf8")
		);
	} catch {
		prepareCache = {};
	}
	return prepareCache!;
}
async function savePrepareCacheIfDirty(): Promise<void> {
	if (!prepareCacheDirty || !prepareCache) return;
	prepareCacheDirty = false;
	await fs.promises
		.writeFile(prepareCachePath(), JSON.stringify(prepareCache), "utf8")
		.catch(() => {});
}

/**
 * Prepara (se manca o e' piu' vecchio degli stem) il .rx3stem di un singolo
 * brano, nel formato pacchetto RX3PKG2 compatibile con la mod rx3-toolkit di
 * Tratosca: vocal (sempre, se presente) + drums (se e' stato separato anche
 * quello). Lo script non tocca mai la USB in questa fase. Gli stem separati
 * vengono cercati come "<trackKey> [vocals].ext" / "<trackKey> [drums].ext"
 * nella cartella stems: stessa convenzione sia che siano stati separati
 * dall'app sia che siano stati scaricati a mano da LALAL.AI e rinominati di
 * conseguenza.
 */
async function prepareOne(
	trackKey: string,
	trackPath: string,
	stemsDir: string,
	rx3StemsFolder?: string | null
): Promise<"prepared" | "skipped" | "missing-vocal"> {
	const outDir = preparedStemsDir(trackKey, rx3StemsFolder);
	const files = await listFolder(stemsDir);
	const vocalFile = files.find((f) => f.toLowerCase().includes("[vocals]"));
	if (!vocalFile) return "missing-vocal";
	const vocalPath = join(stemsDir, vocalFile);
	const drumsFile = files.find((f) => f.toLowerCase().includes("[drums]"));
	const drumsPath = drumsFile ? join(stemsDir, drumsFile) : null;

	// Scorciatoia: se questo brano era gia' stato confermato pronto (anche in
	// un avvio precedente dell'app) con gli stessi file di adesso, e niente e'
	// cambiato da allora, bastano pochi stat() mirati.
	const cache = await loadPrepareCache();
	const cached = cache[trackKey];
	if (
		cached &&
		cached.vocalPath === vocalPath &&
		(cached.drumsPath ?? null) === drumsPath
	) {
		const [vocalStat, rx3Stat, drumsStat] = await Promise.all([
			fs.promises.stat(cached.vocalPath).catch(() => null),
			fs.promises.stat(cached.rx3Path).catch(() => null),
			cached.drumsPath
				? fs.promises.stat(cached.drumsPath).catch(() => null)
				: Promise.resolve(null),
		]);
		if (
			vocalStat &&
			vocalStat.mtimeMs === cached.vocalMtimeMs &&
			rx3Stat &&
			rx3Stat.mtimeMs === cached.rx3MtimeMs &&
			(!cached.drumsPath ||
				(drumsStat && drumsStat.mtimeMs === cached.drumsMtimeMs))
		) {
			return "skipped";
		}
	}

	const already = await listFolder(outDir);
	const existingRx3 = already.find((f) => f.toLowerCase().endsWith(".rx3stem"));
	// Il confronto per mtime qui sotto basta solo quando non ci sono drums da
	// aggiungere: un pacchetto esistente potrebbe essere stato scritto quando
	// i drums non c'erano ancora, e il solo mtime non dice se li contiene
	// gia'. Con i drums presenti si passa sempre dalla ricostruzione completa
	// (sotto), che e' l'unico modo semplice e corretto di saperlo per certo.
	if (existingRx3 && !drumsPath) {
		const rx3Path = join(outDir, existingRx3);
		const [vocalStat, rx3Stat] = await Promise.all([
			fs.promises.stat(vocalPath),
			fs.promises.stat(rx3Path).catch(() => null),
		]);
		if (rx3Stat && rx3Stat.mtimeMs >= vocalStat.mtimeMs) {
			cache[trackKey] = {
				vocalPath,
				vocalMtimeMs: vocalStat.mtimeMs,
				rx3Path,
				rx3MtimeMs: rx3Stat.mtimeMs,
			};
			prepareCacheDirty = true;
			return "skipped";
		}
	}

	await fs.promises.mkdir(outDir, { recursive: true });
	const finalPath = join(outDir, `${trackKey}.rx3stem`);
	await buildRx3Stem(finalPath, trackPath, {
		vocals: vocalPath,
		drums: drumsPath ?? undefined,
	});

	const rx3Stat = await fs.promises.stat(finalPath).catch(() => null);
	if (rx3Stat) {
		const vocalStat = await fs.promises.stat(vocalPath);
		const entry: PrepareCacheEntry = {
			vocalPath,
			vocalMtimeMs: vocalStat.mtimeMs,
			rx3Path: finalPath,
			rx3MtimeMs: rx3Stat.mtimeMs,
		};
		if (drumsPath) {
			const drumsStat = await fs.promises.stat(drumsPath);
			entry.drumsPath = drumsPath;
			entry.drumsMtimeMs = drumsStat.mtimeMs;
		}
		cache[trackKey] = entry;
		prepareCacheDirty = true;
	}
	return "prepared";
}

/**
 * Scansiona in background la libreria e prepara i .rx3stem dei brani che
 * hanno gia' il vocal separato localmente (sia perche' l'app li ha
 * separati, sia perche' sono stati scaricati a mano da LALAL.AI e
 * rinominati con la convenzione "<titolo> [vocals].ext"), mettendoli nella
 * cartella rx3stems: cosi', quando l'utente vuole esportare, il file e' gia'
 * pronto e l'esportazione e' una semplice copia. Condivisa dal pulsante
 * manuale "stems:scanAndPrepare" e dalla scansione automatica della
 * libreria, cosi' questo lavoro avviene da solo ogni volta che l'app si
 * apre, senza bisogno di azioni manuali.
 */
interface ScanProgress {
	current: number;
	total: number;
	trackKey: string;
}

async function scanAndPrepareAll(
	onProgress?: (p: ScanProgress) => void,
	skipIfUnchanged = false
): Promise<{
	prepared: number;
	skipped: number;
	failed: number;
	total: number;
}> {
	const db = await stemsDb();
	const stemsFolder = db.getSetting("stemsFolder");
	const rx3StemsFolder = db.getSetting("rx3StemsFolder");
	const tracks = db.getAllTracks();

	// Fast path: scansione gia' fatta e nulla e' cambiato da allora
	if (skipIfUnchanged && stemsFolder) {
		const state = await loadStemsScanState();
		const stemsDirStat = await fs.promises.stat(stemsFolder).catch(() => null);
		if (
			state &&
			state.trackCount === tracks.length &&
			stemsDirStat &&
			stemsDirStat.mtimeMs === state.stemsFolderMtimeMs
		) {
			return {
				prepared: 0,
				skipped: tracks.length,
				failed: 0,
				total: tracks.length,
			};
		}
	}

	if (!stemsFolder)
		return {
			prepared: 0,
			skipped: 0,
			failed: 0,
			total: 0,
		};
	let prepared = 0,
		skipped = 0,
		failed = 0;
	let completed = 0;
	// Concorrenza limitata invece di un brano alla volta: la stragrande
	// maggioranza dei brani fa solo 1-2 stat() veloci (vedi prepareOne), quindi
	// il collo di bottiglia e' la latenza di tante piccole operazioni disco in
	// sequenza, non la CPU - elaborarne piu' in parallelo (ma non tutte
	// insieme, per non sommergere il disco se molti brani vanno davvero
	// preparati con lo script python) accorcia di molto il tempo totale su
	// librerie grandi, senza cambiare il risultato finale.
	const PREPARE_CONCURRENCY = 8;
	await mapWithConcurrency(tracks, PREPARE_CONCURRENCY, async (track) => {
		const trackKey = trackKeyFromPath(track.path);
		const dir = stemsDirFor(stemsFolder, trackKey);
		try {
			const outcome = await prepareOne(
				trackKey,
				track.path,
				dir,
				rx3StemsFolder
			);
			if (outcome === "prepared") prepared++;
			else if (outcome === "skipped") skipped++;
		} catch {
			failed++;
		} finally {
			completed++;
			onProgress?.({ current: completed, total: tracks.length, trackKey });
		}
	});
	await savePrepareCacheIfDirty();

	// Salvo lo stato della scansione completa per i futuri avvii dell'app:
	// se il numero di tracce e la mtime della cartella Stems non cambiano,
	// la prossima volta si saltera' tutto il ciclo di preparazione.
	if (stemsFolder) {
		const stemsDirStat = await fs.promises.stat(stemsFolder).catch(() => null);
		await saveStemsScanState({
			trackCount: tracks.length,
			stemsFolderMtimeMs: stemsDirStat ? stemsDirStat.mtimeMs : 0,
			scannedAt: Date.now(),
		});
	}

	return {
		prepared,
		skipped,
		failed,
		total: tracks.length,
	};
}

ipcMain.handle("stems:scanAndPrepare", async (event, auto?: boolean) => {
	// Chiamata automatica (all'apertura della pagina Stems o dalla scansione
	// in background all'avvio): se gia' fatta in questa sessione non la rifa'
	// da capo. Se invece l'app e' appena stata riaperta (nuova sessione),
	// controlla lo stato persistente su disco: se la libreria non e' cambiata
	// dall'ultima scansione completa, salta tutto il ciclo di preparazione.
	if (auto && autoPrepareDoneThisRun) {
		return {
			prepared: 0,
			skipped: 0,
			failed: 0,
			total: 0,
			skippedAuto: true,
		};
	}
	// cartelle scollegate: la preparazione fallirebbe brano per brano e
	// verrebbe segnata come fatta; si rifà quando tornano
	if ((await unreachableStemsFolders()).length)
		return {
			prepared: 0,
			skipped: 0,
			failed: 0,
			total: 0,
			unreachable: true,
		};
	const result = await scanAndPrepareAll((p) => {
		if (!event.sender.isDestroyed()) event.sender.send("stems:scanProgress", p);
	}, auto); // auto=true => skip se lo stato su disco e' gia' aggiornato
	autoPrepareDoneThisRun = true;
	return result;
});

/**
 * Conta i file e la dimensione totale della cartella degli stems (quella
 * scelta in Impostazioni → Stems Path), per mostrarlo nella pagina Stems
 * come si fa per la cartella della libreria.
 */
async function folderStats(
	dir: string
): Promise<{ files: number; bytes: number }> {
	let files = 0;
	let bytes = 0;
	let entries: import("fs").Dirent[];
	try {
		entries = await fs.promises.readdir(dir, { withFileTypes: true });
	} catch {
		return { files, bytes };
	}
	for (const entry of entries) {
		const full = join(dir, entry.name);
		if (entry.isDirectory()) {
			const sub = await folderStats(full);
			files += sub.files;
			bytes += sub.bytes;
		} else if (entry.isFile()) {
			files++;
			bytes += (await fs.promises.stat(full).catch(() => null))?.size ?? 0;
		}
	}
	return { files, bytes };
}

// ---------- cartelle Stems e rx3stems non raggiungibili ----------
//
// Come per la libreria: se una delle due cartelle (es. su un disco di rete
// spento) non si raggiunge, nulla deve sembrare "senza stems". La cartella
// Missing Stems resta com'è, le icone non cambiano, le separazioni LALAL.AI
// non partono (consumerebbero minuti senza poter salvare il risultato) e
// l'interfaccia riceve "stems:reachability" e mostra un avviso. Ogni 15 s si
// riprova; quando tornano, si riallinea tutto.

let stemsUnreachable: string[] = [];
let stemsReachTimer: ReturnType<typeof setInterval> | null = null;
let stemsReachCheck: Promise<string[]> | null = null;

async function findUnreachableStemsFolders(): Promise<string[]> {
	const db = await stemsDb();
	const folders = [
		db.getSetting("stemsFolder"),
		db.getSetting("rx3StemsFolder"),
	].filter((f): f is string => !!f);
	const bad = await Promise.all(
		folders.map(async (f) => ((await isFolderReachable(f)) ? null : f))
	);
	return bad.filter((f): f is string => !!f);
}

/** Ricontrolla le due cartelle; restituisce quelle che non si raggiungono. */
function checkStemsReachability(): Promise<string[]> {
	stemsReachCheck ??= (async () => {
		const now = await findUnreachableStemsFolders();
		const was = stemsUnreachable;
		stemsUnreachable = now;
		if (now.join("|") !== was.join("|") && win && !win.isDestroyed())
			win.webContents.send("stems:reachability", { unreachable: now });
		if (now.length && !stemsReachTimer)
			stemsReachTimer = setInterval(() => void checkStemsReachability(), 15000);
		else if (!now.length && stemsReachTimer) {
			clearInterval(stemsReachTimer);
			stemsReachTimer = null;
		}
		if (!now.length && was.length) {
			// tornate: si riprende a osservare e si riallinea Missing Stems
			watchStemsFolder((await stemsDb()).getSetting("stemsFolder"));
			scheduleMissingStemsSync(1000);
		}
		return now;
	})().finally(() => {
		stemsReachCheck = null;
	});
	return stemsReachCheck;
}

/**
 * Cartelle che non si raggiungono. Se si sa già che ne manca qualcuna si
 * risponde subito (il controllo ogni 15 s aggiorna lo stato): una cartella di
 * rete scollegata può far aspettare diversi secondi a ogni tentativo.
 */
function unreachableStemsFolders(): Promise<string[]> {
	if (stemsUnreachable.length) return Promise.resolve(stemsUnreachable);
	return checkStemsReachability();
}

async function assertStemsFoldersReachable() {
	const bad = await unreachableStemsFolders();
	if (bad.length)
		throw new Error(text("stemsUnreachable", { folders: bad.join(", ") }));
}

ipcMain.handle("stems:getReachability", async () => ({
	unreachable: await checkStemsReachability(),
}));

// ---------- brani senza stems ----------
//
// Per chi fa gli stems con l'app LALAL.AI. Dalla pagina Stems si trascinano i
// brani originali nella sua finestra: niente copie, e va bene ogni disco.
// Dove ci sono i collegamenti fisici si può aprire anche la cartella "Missing
// Stems", accanto alla libreria (vedi missing-stems.ts). Nasce al primo clic,
// poi si aggiorna da sola: appena gli stems di un brano compaiono (separati
// qui, importati o messi a mano) il brano sparisce da qui.

const MISSING_STEMS_GROUPS = [
	{ dir: "Vocals & Instrumental", role: "vocals" as const },
	{ dir: "Drums", role: "drums" as const },
];

const isInsideFolder = (child: string, parent: string) => {
	const rel = path.relative(path.resolve(parent), path.resolve(child));
	return !!rel && !rel.startsWith("..") && !path.isAbsolute(rel);
};

/** Accanto alla cartella della libreria, mai dentro (verrebbe scansionata come libreria). */
function missingStemsRoot(library: string, stemsFolder: string): string | null {
	if (!library) return null;
	const root = path.join(path.dirname(path.resolve(library)), "Missing Stems");
	if (isInsideFolder(root, library) || isInsideFolder(root, stemsFolder))
		return null;
	return root;
}

let missingStemsTimer: ReturnType<typeof setTimeout> | null = null;
let missingStemsRunning: Promise<unknown> = Promise.resolve();
let missingStemsCounts: Record<string, number> = {};
let missingStemsTracks: Record<string, string[]> = {};
/** Immagine accanto al puntatore mentre si trascina: quella dei file audio del sistema. */
let dragIcon: NativeImage | null = null;

function scheduleMissingStemsSync(delay = 4000) {
	if (missingStemsTimer) clearTimeout(missingStemsTimer);
	missingStemsTimer = setTimeout(() => {
		missingStemsTimer = null;
		missingStemsRunning = missingStemsRunning
			.then(syncMissingStemsFolder)
			.catch((e) => console.error("[stems] cartella Missing Stems:", e));
	}, delay);
}

async function syncMissingStemsFolder() {
	if (!libraryDbPath) return;
	const db = await stemsDb();
	const stemsFolder = db.getSetting("stemsFolder");
	if (!stemsFolder) return;
	const library = await libraryFolder();
	const root = missingStemsRoot(library, stemsFolder);
	// cartella Stems scollegata: ogni brano sembrerebbe senza stems
	if ((await checkStemsReachability()).includes(stemsFolder)) return;
	// libreria su un disco di rete scollegato: si lascia la cartella com'è
	if (libraryUnreachable || !(await isFolderReachable(library))) return;
	const tracks = db
		.getAllTracks()
		.filter((t) => isInsideFolder(t.path, library) && fs.existsSync(t.path));
	// gli stems si cercano con la stessa chiave della pagina Stems
	const presence = await getStemPresence(
		stemsFolder,
		tracks.map((t) => ({ id: t.id, key: trackKeyFromPath(t.path) }))
	);
	const counts: Record<string, number> = {};
	const missing: Record<string, string[]> = {};
	for (const { role } of MISSING_STEMS_GROUPS) {
		missing[role] = tracks
			.filter((t) => !presence[t.id]?.[role])
			.map((t) => t.path);
		counts[role] = missing[role].length;
	}
	missingStemsCounts = counts;
	missingStemsTracks = missing;
	if (tracks.length && !dragIcon)
		dragIcon = await app.getFileIcon(tracks[0].path).catch(() => null);
	if (win && !win.isDestroyed())
		win.webContents.send("stems:missingChanged", { root, counts });
	// solo i numeri, finché l'utente non apre la cartella
	if (!root || !db.getSetting("missingStemsFolder")) return;
	for (const { dir, role } of MISSING_STEMS_GROUPS)
		await syncLinks(path.join(root, dir), missing[role]);
}

/** Gli stems possono comparire anche da fuori (importati, copiati a mano): la cartella si osserva. */
let stemsWatcher: fs.FSWatcher | null = null;
let stemsWatchSeq = 0;
function watchStemsFolder(folder?: string | null) {
	stemsWatcher?.close();
	stemsWatcher = null;
	const seq = ++stemsWatchSeq;
	if (!folder) return;
	// niente existsSync: su una cartella di rete scollegata bloccherebbe l'app
	void isFolderReachable(folder).then((ok) => {
		if (seq !== stemsWatchSeq) return;
		if (!ok) {
			void checkStemsReachability();
			return;
		}
		try {
			stemsWatcher = fs.watch(folder, { recursive: true }, () =>
				scheduleMissingStemsSync()
			);
			// di solito succede quando una cartella di rete si scollega
			stemsWatcher.on("error", () => void checkStemsReachability());
		} catch (e) {
			console.error("[stems] impossibile osservare la cartella:", e);
		}
	});
}

ipcMain.handle("stems:getMissingFolder", async () => {
	const db = await stemsDb();
	const stemsFolder = db.getSetting("stemsFolder");
	const library = await libraryFolder();
	if (!stemsFolder || !library) return null;
	return {
		root: missingStemsRoot(library, stemsFolder),
		counts: missingStemsCounts,
	};
});

ipcMain.on("stems:dragMissing", (event, role: string) => {
	const files = missingStemsTracks[role] ?? [];
	if (!files.length || libraryUnreachable) return;
	event.sender.startDrag({
		file: files[0],
		files,
		icon:
			dragIcon && !dragIcon.isEmpty()
				? dragIcon
				: nativeImage.createFromPath(
						join(app.getAppPath(), "build", "icon.png")
					),
	});
});

ipcMain.handle("stems:openMissingFolder", async (_, role?: string) => {
	const db = await stemsDb();
	const stemsFolder = db.getSetting("stemsFolder");
	const root = stemsFolder
		? missingStemsRoot(await libraryFolder(), stemsFolder)
		: null;
	if (!root) throw new Error(text("noMissingFolder"));
	const group = MISSING_STEMS_GROUPS.find((g) => g.role === role);
	db.setSetting("missingStemsFolder", "on");
	try {
		// anche se c'è già: la libreria può essere passata su un altro disco
		await syncMissingStemsFolder();
	} catch (error) {
		db.setSetting("missingStemsFolder", "");
		throw error instanceof LinksUnsupported
			? new Error(text("noMissingFolder"))
			: error;
	}
	const dir = group ? path.join(root, group.dir) : root;
	await fs.promises.mkdir(dir, { recursive: true });
	await shell.openPath(dir);
	return true;
});

ipcMain.handle("stems:getFolderStats", async () => {
	const db = await stemsDb();
	const stemsFolder = db.getSetting("stemsFolder");
	if (!stemsFolder) return { files: 0, bytes: 0 };
	return folderStats(stemsFolder);
});

// ---------- stems sulla chiavetta della console (vedi drive-stems.ts) ----------

/** Il .rx3stem pronto di un brano della libreria, o null. */
async function preparedStem(
	trackPath: string,
	rx3StemsFolder?: string | null
): Promise<string | null> {
	const key = trackKeyFromPath(trackPath);
	const dir = preparedStemsDir(key, rx3StemsFolder);
	const files = await fs.promises.readdir(dir).catch(() => [] as string[]);
	const file =
		files.find((f) => f === `${key}.rx3stem`) ??
		files.find((f) => f.toLowerCase().endsWith(".rx3stem"));
	return file ? join(dir, file) : null;
}

async function chooseUsbPath(): Promise<string | null> {
	if (!win) return null;
	const db = await stemsDb();
	const result = await dialog.showOpenDialog(win, {
		title: text("usbDrive"),
		defaultPath: db.getSetting("usbPath") || undefined,
		properties: ["openDirectory"],
	});
	const folder = result.filePaths[0];
	if (folder) db.setSetting("usbPath", folder);
	return folder || null;
}

const driveName = (drive: string) =>
	basename(drive) || drive.replace(/[\\/]+$/, "");

async function drivePlan(drive: string) {
	const db = await stemsDb();
	const folder = db.getSetting("rx3StemsFolder");
	return planDrive(
		drive,
		db.getAllTracks().map((track) => track.path),
		(track) => preparedStem(track, folder)
	);
}

ipcMain.handle("stems:selectUsbPath", chooseUsbPath);

/** La pagina Mod usa la stessa chiavetta. */
ipcMain.handle("stems:useDrive", async (_, drive: string) => {
	if (await isFolderReachable(drive))
		(await stemsDb()).setSetting("usbPath", drive);
});

ipcMain.handle("stems:getDrive", async () => {
	const drive = (await stemsDb()).getSetting("usbPath");
	if (!drive) return null;
	const connected = await isFolderReachable(drive);
	// stems non raggiungibili: i numeri sarebbero sbagliati
	if (!connected || (await unreachableStemsFolders()).length)
		return { name: driveName(drive), connected, tracks: 0, done: 0, ready: 0 };
	const { tracks, done, copies } = await drivePlan(drive);
	return {
		name: driveName(drive),
		connected,
		tracks,
		done,
		ready: copies.length,
		bytes: copies.reduce((sum, { bytes }) => sum + bytes, 0),
	};
});

let driveCopy: { cancelled: boolean } | null = null;

/** Copia sulla chiavetta gli stems pronti dei brani esportati da rekordbox. */
ipcMain.handle("stems:copyToDrive", async (event) => {
	if (driveCopy) return { copied: 0 };
	const job = { cancelled: false };
	driveCopy = job;
	try {
		await assertStemsFoldersReachable();
		const drive = (await stemsDb()).getSetting("usbPath");
		if (!drive || !(await isFolderReachable(drive)))
			throw new Error(text("driveMissing"));
		const { copies } = await drivePlan(drive);
		const missing = await missingSpace(drive, copies);
		if (missing)
			throw new Error(
				text("driveFull", { size: `${Math.ceil(missing / 1e6)} MB` })
			);
		let copied = 0;
		for (const copy of copies) {
			if (job.cancelled) break;
			event.sender.send("stems:driveProgress", {
				current: copied + 1,
				total: copies.length,
			});
			await copyStem(copy);
			copied++;
		}
		return { copied, cancelled: job.cancelled };
	} finally {
		driveCopy = null;
	}
});

ipcMain.handle("stems:cancelDriveCopy", () => {
	if (driveCopy) driveCopy.cancelled = true;
});

/** Un brano solo, dal suo menu: anche prima di averlo esportato da rekordbox. */
ipcMain.handle("stems:exportToUsb", async (_, trackId: number) => {
	await assertStemsFoldersReachable();
	const db = await stemsDb();
	const drive = db.getSetting("usbPath") || (await chooseUsbPath());
	if (!drive) return { cancelled: true };
	const track = db.getTrackById(trackId);
	if (!track) throw new Error(text("trackMissing"));
	const from = await preparedStem(track.path, db.getSetting("rx3StemsFolder"));
	if (!from) throw new Error(text("noPreparedStem"));
	if (!(await isFolderReachable(drive))) throw new Error(text("driveMissing"));
	await copyStem({ from, to: await stemTarget(drive, track.path) });
	return { cancelled: false };
});

// Pagina "Mod": il toolkit della mod RX3 (resources/rx3-mods)
const pages = new Pages();
pages.add("/", join(path.dirname(fileURLToPath(import.meta.url)), "public"));

const rx3Toolkit = registerRx3Toolkit({
	pages,
	resourceFile,
	ffmpeg: bundledFfmpegPath(),
	window: () => win,
	usbPath: async () => (await stemsDb()).getSetting("usbPath") || null,
	log: logAppError,
});

app.on("will-quit", async () => {
	await closeLibraryDb();
});
