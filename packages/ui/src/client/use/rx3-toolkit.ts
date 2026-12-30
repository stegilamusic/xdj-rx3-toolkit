import { computed, reactive } from "vue";

/**
 * Il toolkit della mod RX3 (packages/app/src/rx3-toolkit). Gira in Python: la
 * prima volta la pagina Mod prepara il suo ambiente, poi mostra le sue schermate.
 */
type ToolkitState =
	/** non si sa ancora */
	| "checking"
	/** manca Python */
	| "python"
	/** su Linux manca il pacchetto python3-venv */
	| "venv"
	| "setup"
	| "preparing"
	| "failed"
	| "ready";

const toolkit = reactive({
	state: "checking" as ToolkitState,
	/** versione di Python trovata sul computer */
	python: "",
	stage: "environment" as "environment" | "packages",
	error: "",
});

async function follow(
	request: Promise<{ state: string; reason?: string; python?: string }>
) {
	try {
		const status = await request;
		toolkit.python = status.python ?? "";
		toolkit.state = (
			status.reason === "venv" ? "venv" : status.state
		) as ToolkitState;
	} catch (error) {
		toolkit.error = String((error as Error).message ?? error).replace(
			/^Error invoking remote method '[^']+': (Error: )?/,
			""
		);
		toolkit.state = "failed";
	}
}

let listening = false;

async function checkToolkit() {
	const api = window.api;
	if (toolkit.state === "ready" || toolkit.state === "preparing") return;
	if (!listening) {
		listening = true;
		api.receive(
			"toolkit:setupProgress",
			(stage: "environment" | "packages") => {
				toolkit.stage = stage;
			}
		);
	}
	toolkit.state = "checking";
	await follow(api.invoke("toolkit:status"));
}

async function prepareToolkit() {
	toolkit.stage = "environment";
	toolkit.state = "preparing";
	await follow(window.api.invoke("toolkit:setup"));
}

export const useRx3Toolkit = () => ({
	toolkit,
	isReady: computed(() => toolkit.state === "ready"),
	checkToolkit,
	prepareToolkit,
});
