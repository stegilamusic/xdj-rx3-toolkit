import { reactive } from "vue";
import { errorText } from "@/utils/error-text";

/**
 * Con che cosa si separano gli stems: LALAL.AI o il motore su questo computer
 * (packages/app/src/rx3-toolkit/local-stems.ts). Vale per tutta l'app: pagina
 * Stems e menu dei brani in Libreria.
 */
export type StemEngine = "lalal" | "local";

interface LocalStatus {
	state: "python" | "setup" | "preparing" | "ready";
	device?: string;
	light?: boolean;
	megabytes?: number;
}

const stemEngine = reactive({
	/** null finché le impostazioni non sono state lette */
	name: null as StemEngine | null,
	local: null as LocalStatus | null,
	/** preparazione del motore locale */
	stage: "environment" as "environment" | "torch" | "engine" | "models",
	megabytes: 0,
	total: 0,
	error: "",
});

function setLocal(status: LocalStatus | undefined) {
	stemEngine.local = status ?? null;
	if (status?.megabytes && status.state !== "preparing")
		stemEngine.total = status.megabytes;
}

async function readLocalStatus() {
	stemEngine.error = "";
	try {
		setLocal(await window.api?.invoke("stems:localStatus"));
	} catch (e) {
		stemEngine.error = errorText(e);
	}
}

let checking: Promise<void> | null = null;

/** Il controllo avvia Python: si fa solo per chi usa il motore locale. */
async function checkLocalEngine() {
	if (stemEngine.local?.state === "preparing") return;
	checking ??= readLocalStatus().finally(() => {
		checking = null;
	});
	await checking;
}

async function prepareLocalEngine() {
	stemEngine.error = "";
	stemEngine.stage = "environment";
	stemEngine.megabytes = 0;
	stemEngine.local = { ...stemEngine.local, state: "preparing" };
	try {
		setLocal(await window.api.invoke("stems:localSetup"));
	} catch (e) {
		stemEngine.local = null;
		stemEngine.error = errorText(e);
	}
}

const cancelLocalSetup = () => window.api.invoke("stems:localSetupCancel");

let listening = false;

async function loadStemEngine() {
	const api = window.api;
	if (!api) return;
	if (!listening) {
		listening = true;
		api.receive("stems:localProgress", (progress) => {
			if (progress.stage) stemEngine.stage = progress.stage;
			stemEngine.megabytes = progress.megabytes ?? stemEngine.megabytes;
			stemEngine.total = progress.total ?? stemEngine.total;
		});
	}
	const settings = await api.invoke("stems:getSettings");
	stemEngine.name = settings?.engine ?? "local";
	// può essere stato preparato intanto dalla pagina Mod
	if (stemEngine.name === "local" && stemEngine.local?.state !== "ready")
		await checkLocalEngine();
}

async function chooseStemEngine(name: StemEngine) {
	if (name === stemEngine.name) return;
	stemEngine.name = name;
	await window.api?.invoke("stems:setEngine", name);
	// lo stato già letto resta valido: niente Python a ogni cambio
	if (name === "local" && !stemEngine.local) await checkLocalEngine();
}

export const useStemEngine = () => ({
	stemEngine,
	loadStemEngine,
	chooseStemEngine,
	checkLocalEngine,
	prepareLocalEngine,
	cancelLocalSetup,
});
