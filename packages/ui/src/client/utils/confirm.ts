import { emitter } from "@/utils/emitter";

/**
 * Chiede conferma con una finestra nello stesso stile dell'app, al posto del
 * window.confirm() nativo del sistema operativo (che su Windows appare come
 * una finestra di dialogo estranea all'interfaccia, in stile Windows invece
 * che in stile dell'app). Risolve con true se l'utente confema, false se
 * annulla o chiude la finestra. Il componente che la mostra davvero
 * (TheConfirmModal.vue, montato una sola volta in App.vue) resta in ascolto
 * dell'evento qui sotto.
 */
export function confirmDialog(message: string): Promise<boolean> {
	return new Promise((resolve) => {
		emitter.emit("ConfirmModal:open", { message, resolve });
	});
}
