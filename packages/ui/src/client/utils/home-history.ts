// "Recenti" della Home: artisti, album e playlist della Libreria aperti di recente.
// Resta solo su questo computer e si pulisce da sola: dopo 30 giorni, quando una
// playlist viene eliminata o un album o un artista non è più nella Libreria.
import { ref } from "vue";

export type RecentKind = "artist" | "album" | "playlist";

export interface RecentItem {
	kind: RecentKind;
	/** id della playlist, chiave dell'album o nome dell'artista */
	id: string;
	title: string;
	/** artista dell'album */
	sub?: string;
	image?: string | null;
	/** per riaprire l'album */
	album?: string;
	folder?: string;
	at: number;
}

const RECENT_KEY = "rx3-home-recents";
const MAX_RECENTS = 24;
const MAX_AGE_MS = 30 * 86400 * 1000;

const fresh = <T extends { at: number }>(list: T[]) =>
	list.filter((x) => Date.now() - (x.at || 0) < MAX_AGE_MS);

function read<T>(key: string): T[] {
	try {
		const v = JSON.parse(localStorage.getItem(key) || "[]");
		return Array.isArray(v) ? v : [];
	} catch {
		return [];
	}
}
function write(key: string, list: unknown[]) {
	try {
		localStorage.setItem(key, JSON.stringify(list));
	} catch {
		// spazio pieno: la cronologia non è indispensabile
	}
}

export const recents = ref<RecentItem[]>(fresh(read<RecentItem>(RECENT_KEY)));

export function rememberPage(item: Omit<RecentItem, "at">) {
	if (!item.id || !item.title) return;
	const next = [
		{ ...item, id: String(item.id), at: Date.now() },
		...fresh(recents.value).filter(
			(r) => !(r.kind === item.kind && r.id === String(item.id))
		),
	].slice(0, MAX_RECENTS);
	recents.value = next;
	write(RECENT_KEY, next);
}

/** tiene nei Recenti solo le voci per cui `keep` è vero */
export function pruneRecents(keep: (r: RecentItem) => boolean) {
	const next = recents.value.filter(keep);
	if (next.length === recents.value.length) return;
	recents.value = next;
	write(RECENT_KEY, next);
}

export function forgetPage(kind: RecentKind, id: string | number) {
	pruneRecents((r) => !(r.kind === kind && r.id === String(id)));
}
