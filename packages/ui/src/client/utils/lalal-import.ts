// Importazione degli stems fatti con l'app LALAL.AI (vedi packages/app/src/
// lalal-import.ts). Lo stato sta qui e non nella pagina: cambiando pagina
// l'importazione continua, e tornando si vede a che punto è.
import { reactive } from "vue";
import { errorText } from "./error-text";

interface Result {
	imported: number;
	already: number;
	unknown: number;
	errors: string[];
	problem?: "importFolder" | "stemsFolder";
}

export const lalalImport = reactive({
	running: false,
	/** dura abbastanza da mostrare l'avanzamento (se è un attimo, lampeggerebbe) */
	slow: false,
	progress: null as {
		phase: "copy" | "prepare";
		done: number;
		total: number;
	} | null,
	result: null as Result | null,
});

let listening = false;

export async function importFromLalal() {
	if (lalalImport.running || !window.api) return;
	if (!listening) {
		listening = true;
		window.api.receive(
			"stems:importProgress",
			(progress: typeof lalalImport.progress) => {
				if (lalalImport.running) lalalImport.progress = progress;
			}
		);
	}
	lalalImport.running = true;
	const timer = setTimeout(() => (lalalImport.slow = true), 400);
	try {
		lalalImport.result = await window.api.invoke("stems:importFromLalal");
	} catch (e) {
		lalalImport.result = {
			imported: 0,
			already: 0,
			unknown: 0,
			errors: [errorText(e)],
		};
	} finally {
		clearTimeout(timer);
		Object.assign(lalalImport, { running: false, slow: false, progress: null });
	}
}
