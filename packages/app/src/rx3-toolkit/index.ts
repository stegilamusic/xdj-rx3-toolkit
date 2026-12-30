import { app, dialog, ipcMain, type BrowserWindow } from "electron";
import fs from "node:fs";
import path from "node:path";
import type { Pages } from "../pages.js";
import { text } from "../messages.js";
import { LocalStems, type LocalEngine } from "./local-stems.js";
import { fileFilter, injectBridge, TOOLKIT_ROUTE } from "./page.js";
import { findPython, PythonEnvironment, run } from "./python.js";
import { ToolkitSidecar, type DialogRequest } from "./sidecar.js";

interface ToolkitOptions {
	/** le pagine che la finestra può aprire */
	pages: Pages;
	resourceFile: (...parts: string[]) => string;
	ffmpeg: string | null;
	window: () => BrowserWindow | null;
	/** chiavetta della console scelta nelle impostazioni degli stems */
	usbPath: () => Promise<string | null>;
	log: (message: string) => void;
}

type ToolkitStatus =
	| { state: "ready" }
	/** manca l'ambiente Python del toolkit: si prepara con un clic */
	| { state: "setup"; python: string }
	/** manca Python, o su Linux il pacchetto python3-venv */
	| { state: "python"; reason: "missing" | "venv" };

async function isFolder(folder: string | null): Promise<boolean> {
	if (!folder) return false;
	try {
		return (await fs.promises.stat(folder)).isDirectory();
	} catch {
		return false;
	}
}

/** Quanto scarica l'ambiente del toolkit (requirements.txt). */
const TOOLKIT_MEGABYTES = 40;

/** L'ultimo Python 3.x per cui esiste il motore di separazione (provisioning.py). */
export const SEPARATION_PYTHON =
	process.platform === "darwin" && process.arch === "x64" ? 12 : 13;

/**
 * Il toolkit della mod RX3 (resources/rx3-mods) nella pagina "Mod": le sue
 * schermate le apre la finestra dell'app, il suo Python gira in un processo a
 * parte.
 */
export function registerRx3Toolkit(options: ToolkitOptions) {
	const { resourceFile, window } = options;
	const environment = new PythonEnvironment(
		path.join(app.getPath("userData"), "rx3-toolkit"),
		resourceFile("rx3-bridge", "requirements.txt")
	);
	const sidecar = new ToolkitSidecar({
		python: environment.python,
		server: resourceFile("rx3-bridge", "server.py"),
		toolkit: resourceFile("rx3-mods"),
		cache: environment.cache,
		ffmpegFolder: options.ffmpeg && path.dirname(options.ffmpeg),
		dialog: showDialog,
		progress: (progress) => stems.progress(progress),
		log: options.log,
	});

	options.pages.add(
		`${TOOLKIT_ROUTE}/`,
		resourceFile("rx3-mods", "app", "ui", "web"),
		{ "index.html": injectBridge }
	);
	options.pages.add(
		`${TOOLKIT_ROUTE}/bridge/`,
		resourceFile("rx3-bridge", "web")
	);

	async function showDialog(request: DialogRequest) {
		const parent = window();
		if (!parent) return null;
		if (request.kind === "confirm") {
			const { response } = await dialog.showMessageBox(parent, {
				type: "question",
				message: request.title,
				detail: request.body,
				buttons: [request.accept, request.cancel],
				defaultId: 1,
				cancelId: 1,
				noLink: true,
			});
			return response === 0;
		}
		const { filePaths } = await dialog.showOpenDialog(parent, {
			defaultPath: request.directory || undefined,
			filters: request.types.map(fileFilter),
			properties: [
				request.kind === "folder" ? "openDirectory" : "openFile",
				...(request.multiple ? (["multiSelections"] as const) : []),
			],
		});
		return filePaths;
	}

	/** Avvia il toolkit: se non parte, l'ambiente va preparato di nuovo. */
	async function start(): Promise<ToolkitStatus> {
		try {
			await sidecar.start();
		} catch (error) {
			environment.forget();
			throw error;
		}
		return { state: "ready" };
	}

	async function status(): Promise<ToolkitStatus> {
		if (environment.isReady()) return start();
		const python = await findPython();
		if (!python) return { state: "python", reason: "missing" };
		if (!python.canCreate) return { state: "python", reason: "venv" };
		return { state: "setup", python: python.version };
	}

	async function prepare(): Promise<ToolkitStatus> {
		const python = await findPython();
		if (!python?.canCreate) return status();
		sidecar.stop();
		await environment.prepare(python.path, (stage) =>
			window()?.webContents.send("toolkit:setupProgress", stage)
		);
		return start();
	}

	let preparing: Promise<ToolkitStatus> | null = null;
	function setup(): Promise<ToolkitStatus> {
		preparing ??= prepare().finally(() => {
			preparing = null;
		});
		return preparing;
	}
	ipcMain.handle("toolkit:status", () => preparing ?? status());
	ipcMain.handle("toolkit:setup", setup);
	ipcMain.handle("toolkit:call", (_, method: string, args: unknown[]) =>
		sidecar.call(method, args)
	);
	// chiavetta con cui aprire il toolkit: l'ultima usata lì, o quella degli stems
	ipcMain.handle("toolkit:drive", async (_, last: string | null) => {
		if (await isFolder(last)) return last;
		const usb = await options.usbPath();
		return (await isFolder(usb)) ? usb : null;
	});

	const separationPython = () => findPython(SEPARATION_PYTHON);
	const stems = new LocalStems({
		async probe() {
			const python = await separationPython();
			if (!python?.canCreate) return null;
			const output = await run(python.path, [
				"-I",
				"-X",
				`pycache_prefix=${environment.cache}`,
				resourceFile("rx3-bridge", "local_stems.py"),
				resourceFile("rx3-mods"),
				...(options.ffmpeg ? [path.dirname(options.ffmpeg)] : []),
			]);
			if (!output) throw new Error("local_stems.py non risponde");
			const engine = JSON.parse(output) as LocalEngine;
			if (environment.isReady()) return engine;
			return {
				...engine,
				ready: false,
				megabytes: engine.megabytes + TOOLKIT_MEGABYTES,
			};
		},
		async prepareToolkit() {
			if (environment.isReady()) return;
			const { state } = await setup();
			if (state !== "ready") throw new Error(text("pythonMissing"));
		},
		async install() {
			const python = await separationPython();
			return sidecar.call("app_stems_install", [python?.path]);
		},
		async separate({ source, folder, name, role }) {
			if (!environment.isReady()) throw new Error(text("localNotReady"));
			return sidecar.call("app_stems_separate", [source, folder, name, role]);
		},
		cancel: () => sidecar.call("job_cancel", []),
		async release() {
			if (sidecar.running) await sidecar.call("app_stems_release", []);
		},
		setupProgress: (progress) =>
			window()?.webContents.send("stems:localProgress", progress),
	});
	ipcMain.handle("stems:localStatus", () => stems.status());
	ipcMain.handle("stems:localSetup", () => stems.prepare());
	ipcMain.handle("stems:localSetupCancel", () => stems.cancelPrepare());

	let quitting = false;
	app.on("before-quit", () => {
		quitting = true;
	});
	function stop(): void {
		stems.clear();
		sidecar.stop();
	}
	app.on("will-quit", stop);

	let waiting = false;
	return {
		stems,
		/**
		 * Da chiamare nel "close" della finestra: true se la chiusura deve
		 * aspettare perché il toolkit sta lavorando sulla chiavetta.
		 */
		holdClose(event: { preventDefault: () => void }): boolean {
			if (!sidecar.busy) return false;
			event.preventDefault();
			if (waiting) return true;
			waiting = true;
			void sidecar.close().then((result) => {
				waiting = false;
				if (result === "stay") {
					quitting = false;
					return;
				}
				stop();
				if (quitting) app.quit();
				else window()?.close();
			});
			return true;
		},
	};
}
