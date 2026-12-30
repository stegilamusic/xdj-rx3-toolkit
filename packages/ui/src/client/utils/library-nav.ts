// Navigazione verso la Libreria da altre parti dell'app (es. il player in basso):
// si imposta la destinazione e si apre la rotta "Library", che la legge al montaggio.
import router from "@/router";
import { reactive } from "vue";
import { albumKeyOf } from "@/utils/library-common";

export const libraryNav = reactive({
	albumKey: null as string | null,
	artist: null as string | null,
	/** brano di cui aprire il pannello info */
	infoPath: null as string | null,
	/** playlist da aprire (dalla sidebar) */
	playlistId: null as number | null,
	/** sezione da mostrare (dalla sidebar) */
	section: null as string | null,
	/** testo cercato nella barra in alto: filtra i brani della Libreria */
	search: "",
	/** incrementato a ogni richiesta, così la vista reagisce anche se è già aperta */
	seq: 0,
});

async function goToLibrary() {
	if (router.currentRoute.value.name !== "Library")
		await router.push({ name: "Library" });
}

/** mostra tra i brani quello che si è cercato */
export function goToSearch() {
	libraryNav.section = "tracks";
	libraryNav.playlistId = null;
	libraryNav.seq++;
	return goToLibrary();
}

export function goToAlbum(track: { album?: string; folder?: string }) {
	libraryNav.albumKey = albumKeyOf(track);
	libraryNav.artist = null;
	libraryNav.seq++;
	return goToLibrary();
}

export function goToArtist(name: string) {
	libraryNav.artist = name;
	libraryNav.albumKey = null;
	libraryNav.seq++;
	return goToLibrary();
}

export function goToPlaylist(id: number) {
	libraryNav.search = "";
	libraryNav.playlistId = id;
	libraryNav.section = "playlists";
	libraryNav.seq++;
	return goToLibrary();
}

export function goToSection(section: string) {
	libraryNav.search = "";
	libraryNav.section = section;
	libraryNav.playlistId = null;
	libraryNav.seq++;
	return goToLibrary();
}

export function goToInfo(track: { path: string }) {
	libraryNav.infoPath = track.path;
	libraryNav.seq++;
	return goToLibrary();
}
