// Brani a cui mancano gli stems (vedi packages/app/src/main.ts), da trascinare
// nell'app LALAL.AI. Qui solo il riepilogo.
import { reactive } from "vue";

type Role = "vocals" | "drums";

export const missingStems = reactive({
	/** cartella "Missing Stems", o null se accanto alla libreria non può stare */
	root: null as string | null,
	/** null finché mancano la libreria o la cartella degli stems */
	counts: null as Partial<Record<Role, number>> | null,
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

/** Trascina i brani originali fuori dall'app, come da Esplora risorse. */
export function dragMissingStems(role: Role) {
	window.api?.send("stems:dragMissing", role);
}

/** La prima volta la crea: prima di allora l'app non aggiunge cartelle. */
export function openMissingStems(role: Role) {
	return window.api?.invoke("stems:openMissingFolder", role);
}
