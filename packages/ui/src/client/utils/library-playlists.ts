// Playlist della libreria: stato condiviso (tab Playlist, menu "Aggiungi a playlist", player).
import { forgetPage } from "@/utils/home-history";
import { reactive } from "vue";

export interface Playlist {
	id: number;
	name: string;
	paths: string[];
	created_at: number;
	updated_at: number;
	exported?: { folder: string; files: string[]; at: number };
	cover_id?: string;
}

export interface ExportResult {
	folder: string;
	m3u: string;
	files: string[];
	copied: number;
	skipped: number;
	removed: number;
	missing: string[];
}

export const playlists = reactive({
	list: [] as Playlist[],
	folder: null as string | null,
	loaded: false,
});

function api() {
	if (!window.api)
		throw new Error("Funzione disponibile solo nell'app desktop.");
	return window.api;
}

function upsert(pl: Playlist | undefined) {
	if (!pl) return;
	const i = playlists.list.findIndex((p) => p.id === pl.id);
	if (i >= 0) playlists.list.splice(i, 1, pl);
	else playlists.list.push(pl);
}

export async function loadPlaylists(force = false) {
	if (playlists.loaded && !force) return;
	playlists.list = (await api().invoke("playlists:list")) || [];
	playlists.folder = await api().invoke("playlists:getFolder");
	playlists.loaded = true;
}

export async function createPlaylist(
	name: string,
	paths: string[] = []
): Promise<Playlist> {
	const pl: Playlist = await api().invoke("playlists:create", name, [...paths]);
	upsert(pl);
	return pl;
}

export async function renamePlaylist(id: number, name: string) {
	upsert(await api().invoke("playlists:rename", id, name));
}

export async function setPlaylistTracks(id: number, paths: string[]) {
	upsert(await api().invoke("playlists:setTracks", id, [...paths]));
}

export async function addToPlaylist(id: number, paths: string[]) {
	upsert(await api().invoke("playlists:addTracks", id, [...paths]));
}

export async function deletePlaylist(id: number) {
	await api().invoke("playlists:delete", id);
	playlists.list = playlists.list.filter((p) => p.id !== id);
	forgetPage("playlist", id); // via anche dai Recenti della Home
}

/** Apre il selettore file e imposta l'immagine scelta come copertina della playlist. */
export async function setPlaylistCover(id: number): Promise<boolean> {
	const pl = await api().invoke("playlists:setCover", id);
	if (!pl) return false;
	upsert(pl);
	return true;
}

/** Rimuove la copertina personalizzata (torna al mosaico automatico delle copertine dei brani). */
export async function clearPlaylistCover(id: number) {
	upsert(await api().invoke("playlists:clearCover", id));
}

export async function selectPlaylistFolder(): Promise<string | null> {
	const folder: string | null = await api().invoke("playlists:selectFolder");
	if (folder) playlists.folder = folder;
	return folder;
}

export async function exportPlaylist(id: number): Promise<ExportResult | null> {
	if (!playlists.folder && !(await selectPlaylistFolder())) return null;
	const result: ExportResult = await api().invoke("playlists:export", id);
	await loadPlaylists(true);
	return result;
}

export interface RekordboxExportResult {
	file: string;
	playlists: number;
	tracks: number;
	missing: string[];
}

/** Scrive tutte le playlist in <cartella playlist>/rekordbox.xml (BPM e tonalità inclusi). */
export async function exportRekordboxXml(): Promise<RekordboxExportResult | null> {
	if (!playlists.folder && !(await selectPlaylistFolder())) return null;
	return api().invoke("playlists:exportRekordbox");
}

export function openFolder(folder: string) {
	api().invoke("playlists:openFolder", folder);
}

// ---------- menu "Aggiungi a playlist" (montato una volta in App.vue) ----------
export const playlistMenu = reactive({
	open: false,
	x: 0,
	y: 0,
	paths: [] as string[],
});

export function openPlaylistMenu(e: MouseEvent, paths: string[]) {
	const r = (e.currentTarget as HTMLElement | null)?.getBoundingClientRect();
	playlistMenu.x = r ? r.left : e.clientX;
	playlistMenu.y = r ? r.bottom + 4 : e.clientY;
	playlistMenu.paths = paths;
	playlistMenu.open = true;
	loadPlaylists().catch(() => {});
}
