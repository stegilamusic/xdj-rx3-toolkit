// Libreria e mix della Home condivisi tra la Home e la pagina di un mix, così aprire
// un mix non rilegge la Libreria e mostra esattamente gli stessi brani della card.
import { artistPhoto } from "@/utils/artist-photos";
import { artistMixes, type HomeMix } from "@/utils/home-mixes";
import { loadLibraryFolder } from "@/utils/library-background";
import {
	coverFallback,
	onCoverError,
	toCamelot,
	type LibTrack,
} from "@/utils/library-common";
import { computed, ref } from "vue";

export const homeLibrary = ref<LibTrack[]>([]);
export const homeLibraryLoaded = ref(false);
let pending: Promise<void> | null = null;

/** legge i brani della Libreria; senza `force` riusa quelli già letti */
export function loadHomeLibrary(force = false): Promise<void> {
	if (pending) return pending;
	if (homeLibraryLoaded.value && !force) return Promise.resolve();
	if (!window.api) return Promise.resolve();
	pending = (async () => {
		try {
			const folder = await loadLibraryFolder();
			if (!folder) return;
			const raw: LibTrack[] =
				(await window.api.invoke("library:getTracks", folder)) || [];
			homeLibrary.value = raw.map((tr) => ({
				...tr,
				_camelot: toCamelot(tr.musical_key),
			}));
			homeLibraryLoaded.value = true;
		} catch {
			// senza libreria la Home resta con le sole scorciatoie
		} finally {
			pending = null;
		}
	})();
	return pending;
}

export const homeArtistMixes = computed(() =>
	artistMixes(homeLibrary.value, artistPhoto)
);

/** colori delle fasce sulle copertine dei mix */
export const MIX_COLORS = [
	"#1ed760",
	"#ffc864",
	"#ff4632",
	"#f59bd5",
	"#a0e3f5",
	"#c5b5f5",
	"#f59b23",
	"#9cf0e1",
];

/** colore della fascia di un mix */
export function mixColor(key: string): string {
	const i = homeArtistMixes.value.findIndex((m) => m.key === key);
	return MIX_COLORS[Math.max(i, 0) % MIX_COLORS.length];
}

export function findHomeMix(key: string): HomeMix<LibTrack> | null {
	return homeArtistMixes.value.find((m) => m.key === key) || null;
}

/** copertina di un brano della Libreria (con il ripiego se il file in cache manca) */
export function libCover(id?: string): string | null {
	if (!id) return null;
	if (id in coverFallback) return coverFallback[id];
	return `rx3-cover://covers/${id}`;
}
export function libCoverError(id?: string) {
	if (id) onCoverError({ cover_id: id } as LibTrack);
}
