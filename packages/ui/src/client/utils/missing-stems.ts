// Cartella "Missing Stems" (vedi packages/app/src/main.ts): i brani a cui mancano
// gli stems, pronti da trascinare nell'app LALAL.AI. Qui solo il riepilogo.
import { reactive } from "vue";

export const missingStems = reactive({
	root: "",
	counts: {} as Record<string, number>,
});

let listening = false;

export async function loadMissingStems() {
	const api = window.api;
	if (!api?.invoke) return;
	if (!listening) {
		listening = true;
		// l'app la riallinea da sola quando cambiano stems o libreria
		api.receive("stems:missingChanged", (data: typeof missingStems) => {
			Object.assign(missingStems, data);
		});
	}
	const result = await api.invoke("stems:getMissingFolder").catch(() => null);
	if (result) Object.assign(missingStems, result);
}

/** La prima volta la crea: prima di allora l'app non aggiunge cartelle. */
export function openMissingStems(role?: "vocals" | "drums") {
	return window.api?.invoke("stems:openMissingFolder", role);
}
