import { reactive, ref } from "vue";

/** Incrementato ogni volta che uno stem viene creato: Libreria e Stems lo
 *  osservano per aggiornare le targhette senza ricaricare tutti i brani. */
export const stemRefreshTick = ref(0);

export function notifyStemChanged() {
	stemRefreshTick.value++;
}

/** Separazioni in corso, per separatingKey: valgono per tutta l'app, così la pagina
 *  Stems le ritrova anche se nel frattempo si è andati altrove. */
export const separatingRoles = reactive<Record<string, boolean>>({});

/** La strumentale nasce insieme alla voce: è la stessa separazione. */
export const separatingKey = (trackId: number, role: string) =>
	`${trackId}:${role === "instrumental" ? "vocals" : role}`;
