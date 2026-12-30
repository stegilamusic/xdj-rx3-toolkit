// Foto degli artisti scelte dall'utente. I file musicali non le contengono: finché
// non se ne sceglie una, le pagine mostrano la copertina di un brano dell'artista.
import { readStorage, writeStorage } from "@/utils/library-common";
import { reactive } from "vue";

const KEY = "rx3-artist-photos";

/** nome dell'artista in minuscolo → id dell'immagine nella cartella delle copertine */
function readPhotos(): Record<string, string> {
	try {
		return JSON.parse(readStorage(KEY) || "{}");
	} catch {
		return {};
	}
}

const photos = reactive(readPhotos());

export function artistPhoto(name?: string | null): string | null {
	const id = name ? photos[name.toLowerCase()] : null;
	return id ? `rx3-cover://covers/${id}` : null;
}

export function removeArtistPhoto(name: string) {
	delete photos[name.toLowerCase()];
	writeStorage(KEY, JSON.stringify(photos));
}

/** apre la scelta del file e usa l'immagine come foto dell'artista */
export function pickArtistPhoto(name: string): Promise<boolean> {
	return new Promise((resolve) => {
		const input = document.createElement("input");
		input.type = "file";
		input.accept = "image/jpeg,image/png,image/webp";
		input.onchange = async () => {
			const file = input.files?.[0];
			resolve(file ? await saveArtistPhoto(name, file) : false);
		};
		input.oncancel = () => resolve(false);
		input.click();
	});
}

async function saveArtistPhoto(name: string, file: Blob): Promise<boolean> {
	const data = new Uint8Array(await file.arrayBuffer());
	const id: string | null = await window.api?.invoke(
		"artists:savePhoto",
		data,
		file.type
	);
	if (!id) return false;
	photos[name.toLowerCase()] = id;
	writeStorage(KEY, JSON.stringify(photos));
	return true;
}
