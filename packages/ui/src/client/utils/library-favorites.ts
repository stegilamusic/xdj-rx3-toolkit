// Preferiti della libreria (cuore): un insieme di percorsi condiviso da schede, elenco, menu e player.
import { reactive } from "vue";

export const favorites = reactive(new Set<string>());

/** Inizializza dai brani letti dal database (campo favorite). */
export function setFavoritesFrom(
	tracks: { path: string; favorite?: number }[]
) {
	favorites.clear();
	for (const tr of tracks) if (tr.favorite) favorites.add(tr.path);
}

export function isFavorite(
	track: { path: string } | null | undefined
): boolean {
	return !!track && favorites.has(track.path);
}

export async function toggleFavorite(track: {
	path: string;
	favorite?: number;
}) {
	const next = !favorites.has(track.path);
	if (next) favorites.add(track.path);
	else favorites.delete(track.path);
	track.favorite = next ? 1 : 0;
	try {
		await window.api?.invoke("library:setFavorite", track.path, next);
	} catch {
		// ripristino in caso di errore
		if (next) favorites.delete(track.path);
		else favorites.add(track.path);
		track.favorite = next ? 0 : 1;
	}
}
