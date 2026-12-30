// Freccia "indietro" in alto a sinistra (e Alt+←): prima chiude la pagina aperta
// dentro una vista (es. una playlist nella Libreria), poi torna alla rotta precedente.
import router from "@/router";

type BackHandler = () => boolean;
const handlers: BackHandler[] = [];

/** registra chi può gestire "indietro"; restituisce la funzione per toglierlo */
export function onBack(handler: BackHandler) {
	handlers.push(handler);
	return () => {
		const i = handlers.indexOf(handler);
		if (i >= 0) handlers.splice(i, 1);
	};
}

export function goBack() {
	for (let i = handlers.length - 1; i >= 0; i--) if (handlers[i]()) return;
	router.back();
}
