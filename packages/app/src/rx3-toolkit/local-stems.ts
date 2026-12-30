import type { StemsProgress } from "./sidecar.js";

/** La risposta di local_stems.py: vedi status() in resources/rx3-bridge. */
export interface LocalEngine {
	ready: boolean;
	/** cuda, rocm, directml, mps o cpu */
	device: string;
	/** la scheda video non può usare i modelli migliori: se ne usano di leggeri */
	light: boolean;
	/** quanto resta da scaricare */
	megabytes: number;
}

export type LocalStemsStatus =
	/** manca un Python della versione giusta */
	| { state: "python" }
	| ({ state: "setup" | "preparing" | "ready" } & Omit<LocalEngine, "ready">);

export interface LocalStemsRequest {
	id: string;
	source: string;
	folder: string;
	/** nome del brano, da cui nascono quelli dei file: "<name> [vocals].flac" */
	name: string;
	role: "vocals" | "drums";
}

export interface LocalStemsHost {
	/** null se manca Python */
	probe: () => Promise<LocalEngine | null>;
	/** prepara l'ambiente del toolkit, se non c'è */
	prepareToolkit: () => Promise<void>;
	install: () => Promise<unknown>;
	separate: (request: LocalStemsRequest) => Promise<unknown>;
	/** ferma la preparazione o la separazione in corso */
	cancel: () => Promise<unknown>;
	/** libera la memoria della scheda video */
	release: () => Promise<unknown>;
	setupProgress: (progress: StemsProgress) => void;
}

interface Job extends LocalStemsRequest {
	onProgress: (percent: number) => void;
	result: Promise<boolean>;
	settle: (done: boolean) => void;
	fail: (error: unknown) => void;
}

/** Il toolkit risponde { ok, value } oppure { ok: false, error }. */
function unwrap(answer: unknown): Record<string, unknown> {
	const { ok, value, error } = answer as {
		ok: boolean;
		value?: Record<string, unknown>;
		error?: string;
	};
	if (!ok) throw new Error(error);
	return value ?? {};
}

/**
 * La separazione degli stems su questo computer, con il motore del toolkit.
 * Un brano alla volta: due insieme non entrerebbero nella memoria della scheda
 * video.
 */
export class LocalStems {
	private readonly queue: Job[] = [];
	private current: Job | null = null;
	private working = false;
	private setup: Promise<void> | null = null;
	private setupStep: "toolkit" | "engine" | "cancelled" = "toolkit";

	constructor(private readonly host: LocalStemsHost) {}

	async status(): Promise<LocalStemsStatus> {
		const engine = await this.host.probe();
		if (!engine) return { state: "python" };
		const { ready, ...rest } = engine;
		const state = this.setup ? "preparing" : ready ? "ready" : "setup";
		return { state, ...rest };
	}

	async prepare(): Promise<LocalStemsStatus> {
		this.setup ??= this.install().finally(() => {
			this.setup = null;
		});
		await this.setup;
		return this.status();
	}

	private async install(): Promise<void> {
		this.setupStep = "toolkit";
		this.host.setupProgress({ stage: "environment" });
		await this.host.prepareToolkit();
		if (this.cancelledSetup()) return;
		this.setupStep = "engine";
		unwrap(await this.host.install());
	}

	private cancelledSetup(): boolean {
		return this.setupStep === "cancelled";
	}

	async cancelPrepare(): Promise<void> {
		if (!this.setup) return;
		// l'ambiente del toolkit è questione di secondi: ci si ferma subito dopo
		if (this.setupStep === "engine") await this.host.cancel();
		else this.setupStep = "cancelled";
	}

	/** true se i file sono pronti, false se la separazione è stata annullata */
	separate(
		request: LocalStemsRequest,
		onProgress: (percent: number) => void
	): Promise<boolean> {
		const same = [this.current, ...this.queue].find(
			(job) => job?.id === request.id
		);
		if (same) return same.result;
		let settle!: Job["settle"], fail!: Job["fail"];
		const result = new Promise<boolean>((resolve, reject) => {
			settle = resolve;
			fail = reject;
		});
		this.queue.push({ ...request, onProgress, result, settle, fail });
		void this.work();
		return result;
	}

	async cancel(id: string): Promise<void> {
		if (this.current?.id === id) {
			await this.host.cancel();
			return;
		}
		const index = this.queue.findIndex((job) => job.id === id);
		if (index >= 0) this.queue.splice(index, 1)[0].settle(false);
	}

	progress(progress: StemsProgress): void {
		if (progress.percent === undefined) this.host.setupProgress(progress);
		else this.current?.onProgress(progress.percent);
	}

	/** L'app si chiude: ciò che è in coda non deve partire. */
	clear(): void {
		for (const { settle } of this.queue.splice(0)) settle(false);
	}

	private async work(): Promise<void> {
		if (this.working) return;
		this.working = true;
		do {
			while ((this.current = this.queue.shift() ?? null)) {
				const { settle, fail } = this.current;
				try {
					settle(!unwrap(await this.host.separate(this.current)).cancelled);
				} catch (error) {
					fail(error);
				}
			}
			// coda finita; un brano arrivato nel frattempo aspetta la fine
			await this.host.release().catch(() => undefined);
		} while (this.queue.length);
		this.working = false;
	}
}
