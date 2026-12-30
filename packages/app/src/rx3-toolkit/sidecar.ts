import { spawn, type ChildProcessWithoutNullStreams } from "node:child_process";
import fs from "node:fs";
import { createInterface } from "node:readline";
import { cleanEnv } from "./python.js";

/** Una finestra di scelta o di conferma chiesta dal toolkit. */
export type DialogRequest =
	| {
			kind: "open" | "folder";
			directory: string;
			multiple: boolean;
			types: string[];
	  }
	| {
			kind: "confirm";
			title: string;
			body: string;
			accept: string;
			cancel: string;
	  };

/** Dalla separazione arriva "percent", dalla preparazione del motore il resto. */
export interface StemsProgress {
	percent?: number;
	stage?: "environment" | "torch" | "engine" | "models";
	megabytes?: number;
	total?: number;
}

export interface SidecarOptions {
	python: string;
	/** resources/rx3-bridge/server.py */
	server: string;
	/** resources/rx3-mods */
	toolkit: string;
	/** dove Python tiene i file compilati: la cartella dell'app può essere in sola lettura */
	cache: string;
	/** cartella del ffmpeg compreso nell'app */
	ffmpegFolder: string | null;
	dialog: (request: DialogRequest) => Promise<string[] | boolean | null>;
	/** a che punto è il lavoro chiesto dalla pagina Stems */
	progress?: (progress: StemsProgress) => void;
	log: (message: string) => void;
}

type CloseResult = "closed" | "stay";

/** Le righe scritte da server.py. */
type SidecarMessage =
	| { type: "ready" }
	| { type: "answer"; id: number; answer: unknown }
	| { type: "busy"; running: boolean }
	| ({ type: "progress" } & StemsProgress)
	| ({ type: "dialog"; id: number } & DialogRequest)
	| { type: CloseResult };

const START_TIMEOUT = 60_000;

/**
 * Il processo Python del toolkit (resources/rx3-bridge/server.py): parte alla
 * prima richiesta e, se si ferma, riparte alla successiva.
 */
export class ToolkitSidecar {
	/** una mod, una separazione o un salvataggio sono in corso */
	busy = false;
	private child: ChildProcessWithoutNullStreams | null = null;
	private started: Promise<void> | null = null;
	private readonly pending = new Map<
		number,
		{ resolve: (answer: unknown) => void; reject: (error: Error) => void }
	>();
	private number = 0;
	private closing: ((result: CloseResult) => void) | null = null;

	constructor(private readonly options: SidecarOptions) {}

	get running(): boolean {
		return this.child !== null;
	}

	start(): Promise<void> {
		this.started ??= new Promise<void>((resolve, reject) => {
			const { python, server, toolkit, cache, ffmpegFolder } = this.options;
			fs.mkdirSync(cache, { recursive: true });
			const args = ["-I", "-X", `pycache_prefix=${cache}`, server, toolkit];
			if (ffmpegFolder) args.push(ffmpegFolder);
			const child = spawn(python, args, {
				windowsHide: true,
				env: cleanEnv(),
				cwd: cache,
			});
			this.child = child;
			let errors = "";
			let ready = false;
			const timer = setTimeout(() => child.kill(), START_TIMEOUT);
			child.stderr.on("data", (data: Buffer) => {
				errors = (errors + data.toString()).slice(-4000);
			});
			// una scrittura verso un processo appena finito: ci pensa "close"
			child.stdin.on("error", () => undefined);
			createInterface({ input: child.stdout }).on("line", (line) => {
				const message: SidecarMessage = JSON.parse(line);
				if (message.type === "ready") {
					ready = true;
					clearTimeout(timer);
					resolve();
				} else if (this.child === child) this.receive(message);
			});
			child.on("error", (error) => {
				errors = error.message;
			});
			child.on("close", (code) => {
				clearTimeout(timer);
				const error = new Error(errors.trim() || `Python: codice ${code}`);
				if (!ready || code) this.options.log(`toolkit RX3: ${error.message}`);
				reject(error);
				if (this.child === child) this.release(error);
			});
		});
		return this.started;
	}

	async call(method: string, args: unknown[]): Promise<unknown> {
		await this.start();
		const id = ++this.number;
		return new Promise((resolve, reject) => {
			this.pending.set(id, { resolve, reject });
			this.send({ type: "call", id, method, args });
		});
	}

	/**
	 * Prima di chiudere l'app: se c'è un'attività in corso il toolkit chiede
	 * conferma, la annulla e aspetta che i file siano a posto.
	 */
	close(): Promise<CloseResult> {
		if (!this.child) return Promise.resolve("closed");
		return new Promise((resolve) => {
			this.closing = resolve;
			this.send({ type: "close" });
		});
	}

	/** Alla fine di stdin il processo annulla ciò che resta ed esce da solo. */
	stop(): void {
		const child = this.child;
		if (!child) return;
		this.release(new Error("toolkit RX3 fermato"));
		child.stdin.end();
	}

	private release(reason: Error): void {
		this.child = null;
		this.started = null;
		this.busy = false;
		for (const { reject } of this.pending.values()) reject(reason);
		this.pending.clear();
		this.finishClose("closed");
	}

	private finishClose(result: CloseResult): void {
		this.closing?.(result);
		this.closing = null;
	}

	private send(message: object): void {
		this.child?.stdin.write(`${JSON.stringify(message)}\n`);
	}

	private receive(message: SidecarMessage): void {
		switch (message.type) {
			case "answer":
				this.pending.get(message.id)?.resolve(message.answer);
				this.pending.delete(message.id);
				break;
			case "busy":
				this.busy = message.running;
				break;
			case "progress":
				this.options.progress?.(message);
				break;
			case "dialog":
				this.options
					.dialog(message)
					.catch((error) => {
						this.options.log(`toolkit RX3: ${error}`);
						return null;
					})
					.then((result) =>
						this.send({ type: "dialog", id: message.id, result })
					);
				break;
			case "closed":
			case "stay":
				this.finishClose(message.type);
				break;
		}
	}
}
