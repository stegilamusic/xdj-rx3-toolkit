// Pannello "In riproduzione" a destra: aperto/chiuso, ricordato tra un avvio e l'altro.
import { reactive, watch } from "vue";

const KEY = "rx3-now-panel";

export const nowPanel = reactive({
	open: (() => {
		try {
			return localStorage.getItem(KEY) !== "0";
		} catch {
			return true;
		}
	})(),
});

watch(
	() => nowPanel.open,
	(open) => {
		try {
			localStorage.setItem(KEY, open ? "1" : "0");
		} catch {
			/* archiviazione non disponibile */
		}
	}
);

export function toggleNowPanel() {
	nowPanel.open = !nowPanel.open;
}

/** Playlist da cui si sta ascoltando: la coda coincide con i suoi brani. */
export function playingPlaylist(
	queue: { path: string }[],
	list: { id: number; name: string; paths: string[] }[]
) {
	if (!queue.length) return null;
	const queued = new Set(queue.map((tr) => tr.path));
	return (
		list.find(
			(p) =>
				p.paths.length === queued.size && p.paths.every((x) => queued.has(x))
		) || null
	);
}
