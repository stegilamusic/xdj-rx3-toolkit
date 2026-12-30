// Menu "tre puntini" di un brano (montato una volta in App.vue, aperto da TrackActions).
import { reactive } from "vue";
import type { PlayerTrack } from "@/utils/library-player";

export const trackMenu = reactive({
	open: false,
	x: 0,
	y: 0,
	track: null as (PlayerTrack & { favorite?: number }) | null,
	/** elenco da cui proseguire se si sceglie "Riproduci" */
	queue: [] as PlayerTrack[],
});

export function openTrackMenu(
	e: MouseEvent,
	track: PlayerTrack,
	queue: PlayerTrack[] = []
) {
	const r = (e.currentTarget as HTMLElement | null)?.getBoundingClientRect();
	trackMenu.x = r ? r.right : e.clientX;
	trackMenu.y = r ? r.bottom + 4 : e.clientY;
	trackMenu.track = track;
	trackMenu.queue = queue;
	trackMenu.open = true;
}
