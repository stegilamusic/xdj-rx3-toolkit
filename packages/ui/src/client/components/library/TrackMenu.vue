<script setup lang="ts">
import { splitArtists } from "@/utils/library-common";
import { isFavorite, toggleFavorite } from "@/utils/library-favorites";
import { goToAlbum, goToArtist, goToInfo } from "@/utils/library-nav";
import {
	addToQueue,
	play,
	player,
	playNext,
	showQueue,
	stop as stopPlayer,
} from "@/utils/library-player";
import { reloadLibraryViews } from "@/utils/library-background";
import { loadPlaylists, openPlaylistMenu } from "@/utils/library-playlists";
import { confirmDialog } from "@/utils/confirm";
import { trackMenu } from "@/utils/library-track-menu";
import {
	notifyStemChanged,
	separatingKey,
	separatingRoles,
} from "@/utils/stem-refresh";
import { stemsFoldersReady } from "@/utils/stems-reach";
import { errorText } from "@/utils/error-text";
import { toast } from "@/utils/toasts";
import {
	computed,
	nextTick,
	onBeforeUnmount,
	onMounted,
	ref,
	watch,
} from "vue";
import { useI18n } from "vue-i18n";

const { t } = useI18n();
const menu = ref<HTMLElement | null>(null);

const tr = computed(() => trackMenu.track);
const artists = computed(() => splitArtists(tr.value?.artist).slice(0, 3));

// il menu resta dentro la finestra (si apre a sinistra del pulsante e, se serve, verso l'alto)
const menuStyle = ref({ left: "0px", top: "0px" });

function computePosition() {
	const w = 250;
	const h = menu.value?.offsetHeight || 520;
	const left = Math.max(
		8,
		Math.min(trackMenu.x - w, window.innerWidth - w - 8)
	);
	const top =
		trackMenu.y + h > window.innerHeight
			? Math.max(8, window.innerHeight - h - 8)
			: trackMenu.y;
	menuStyle.value = { left: left + "px", top: top + "px" };
}

watch(
	() => trackMenu.open,
	(open) => {
		if (open) nextTick(computePosition);
	}
);

function close() {
	trackMenu.open = false;
}

function run(fn: () => unknown) {
	fn();
	close();
}
/** azioni che portano a un'altra pagina: chiudono anche il player a schermo intero */
function go(fn: () => unknown) {
	player.full = false;
	run(fn);
}

function doPlayNext() {
	if (!tr.value) return;
	playNext(tr.value);
	toast(t("library.menu.playNextDone"), "queue_play_next");
}
function doAddQueue() {
	if (!tr.value) return;
	addToQueue(tr.value);
	toast(t("library.menu.addQueueDone"), "add_to_queue");
}
function doPlaylist() {
	if (!tr.value) return;
	const path = tr.value.path;
	close();
	// il menu delle playlist si apre nello stesso punto del menu del brano
	const at = {
		currentTarget: null,
		clientX: Math.max(8, trackMenu.x - 260),
		clientY: trackMenu.y,
	};
	openPlaylistMenu(at as unknown as MouseEvent, [path]);
}
function openFolder() {
	if (tr.value) window.api?.invoke("library:openInFolder", tr.value.path);
}

/**
 * Separa un solo ruolo (vocal o drums) con il motore scelto nella pagina Stems
 * (LALAL.AI o questo computer), invece che entrambi
 * insieme: l'utente preferisce poterli lanciare separatamente dal menu del
 * brano in libreria. Il bass non e' tra i ruoli proposti qui (vedi
 * packages/app/src/main.ts): non e' supportato come stem separato dalla
 * console.
 */
async function doCreateStemRole(role: "vocals" | "drums") {
	if (!tr.value?.id) return;
	// il risultato non si potrebbe salvare: niente minuti LALAL.AI consumati
	if (!stemsFoldersReady()) return;
	const roleLabel = t(`stemsPage.roles.${role}`);
	const key = separatingKey(tr.value.id, role);
	if (separatingRoles[key]) return;
	separatingRoles[key] = true;
	try {
		toast(
			t("library.menu.stems.creatingStem", { role: roleLabel }),
			"graphic_eq"
		);
		const result = await window.api?.invoke(
			"stems:createRole",
			tr.value.id,
			tr.value.path,
			role
		);
		if (result?.cancelled) return;
		toast(
			t("library.menu.stems.stemCreated", { role: roleLabel }),
			"graphic_eq"
		);
		notifyStemChanged();
		// L'audio dello stem e' comunque stato separato correttamente: solo la
		// preparazione del file per la console (passo locale, non consuma
		// minuti LALAL.AI) puo' essere fallita - lo segnaliamo a parte invece
		// di farlo passare inosservato.
		if (result?.rx3StemError)
			toast(
				t("library.menu.stems.rx3PrepareFailed", {
					error: result.rx3StemError,
				}),
				"error"
			);
	} catch (e) {
		toast(
			errorText(e, t("library.menu.stems.stemFailed", { role: roleLabel })),
			"error"
		);
	} finally {
		delete separatingRoles[key];
	}
}

async function doExportStemToUsb() {
	if (!tr.value?.id) return;
	try {
		const result = await window.api?.invoke("stems:exportToUsb", tr.value.id);
		if (result?.cancelled) return;
		toast(t("library.menu.stems.stemExported", { role: "vocal" }), "usb");
	} catch (e) {
		toast(
			e instanceof Error ? e.message : t("library.menu.stems.stemExportFailed"),
			"error"
		);
	}
}

/** Toglie il brano dalla libreria: il file va nel Cestino, da dove si può ripristinare. */
async function doRemove() {
	const track = tr.value;
	if (!track) return;
	close();
	const name = track.title || track.filename || track.path;
	if (!(await confirmDialog(t("library.menu.removeConfirm", { name })))) return;
	// un file in riproduzione resta aperto e Windows non lo sposta
	if (player.current?.path === track.path) stopPlayer();
	try {
		const ok = await window.api?.invoke("library:removeTrack", track.path);
		if (!ok) throw new Error(t("library.menu.removeFailed"));
		toast(t("library.menu.removeDone", { name }), "delete");
		await reloadLibraryViews();
		loadPlaylists(true).catch(() => undefined);
	} catch (e) {
		toast(
			e instanceof Error && e.message
				? e.message
				: t("library.menu.removeFailed"),
			"error"
		);
	}
}

function onDocClick(e: MouseEvent) {
	if (trackMenu.open && menu.value && !menu.value.contains(e.target as Node))
		close();
}
function onKey(e: KeyboardEvent) {
	if (e.key === "Escape") close();
}
onMounted(() => {
	document.addEventListener("mousedown", onDocClick, true);
	window.addEventListener("keydown", onKey);
	window.addEventListener("resize", close);
});
onBeforeUnmount(() => {
	document.removeEventListener("mousedown", onDocClick, true);
	window.removeEventListener("keydown", onKey);
	window.removeEventListener("resize", close);
});
</script>

<template>
	<Teleport to="body">
		<div
			v-if="trackMenu.open && tr"
			ref="menu"
			class="tmenu"
			:style="menuStyle"
			role="menu"
		>
			<p class="tmenu__head">
				<b class="truncate">{{ tr.title || tr.filename }}</b>
				<span class="truncate">{{ tr.artist }}</span>
			</p>

			<button
				class="tmenu__item"
				role="menuitem"
				@click="run(() => play(tr!, trackMenu.queue))"
			>
				<i class="material-icons">play_arrow</i>{{ t("library.menu.play") }}
			</button>
			<button class="tmenu__item" role="menuitem" @click="run(doPlayNext)">
				<i class="material-icons">queue_play_next</i
				>{{ t("library.menu.playNext") }}
			</button>
			<button class="tmenu__item" role="menuitem" @click="run(doAddQueue)">
				<i class="material-icons">add_to_queue</i
				>{{ t("library.menu.addQueue") }}
			</button>
			<button class="tmenu__item" role="menuitem" @click="doPlaylist">
				<i class="material-icons">playlist_add</i
				>{{ t("library.playlists.add") }}
			</button>
			<button
				class="tmenu__item"
				role="menuitem"
				@click="run(() => toggleFavorite(tr!))"
			>
				<i class="material-icons" :class="{ tmenu__fav: !isFavorite(tr) }">{{
					isFavorite(tr) ? "favorite_border" : "favorite"
				}}</i>
				{{
					isFavorite(tr)
						? t("library.menu.unfavorite")
						: t("library.menu.favorite")
				}}
			</button>

			<div class="tmenu__sep"></div>

			<button
				v-for="a in artists"
				:key="a"
				class="tmenu__item"
				role="menuitem"
				@click="go(() => goToArtist(a))"
			>
				<i class="material-icons">person</i>
				<span class="truncate">{{
					t("library.menu.goArtist", { name: a })
				}}</span>
			</button>
			<button
				v-if="tr.album"
				class="tmenu__item"
				role="menuitem"
				@click="go(() => goToAlbum(tr!))"
			>
				<i class="material-icons">album</i>
				<span class="truncate">{{
					t("library.menu.goAlbum", { name: tr.album })
				}}</span>
			</button>
			<button
				v-if="player.current"
				class="tmenu__item"
				role="menuitem"
				@click="run(showQueue)"
			>
				<i class="material-icons">queue_music</i>{{ t("library.menu.goQueue") }}
			</button>

			<div class="tmenu__sep"></div>

			<button
				class="tmenu__item"
				role="menuitem"
				@click="go(() => goToInfo(tr!))"
			>
				<i class="material-icons">info</i>{{ t("library.info.open") }}
			</button>
			<button class="tmenu__item" role="menuitem" @click="run(openFolder)">
				<i class="material-icons">folder_open</i>{{ t("library.openInFolder") }}
			</button>

			<div class="tmenu__sep"></div>

			<button
				class="tmenu__item"
				role="menuitem"
				@click="run(() => doCreateStemRole('vocals'))"
			>
				<i class="material-icons">mic</i
				>{{ t("library.menu.stems.createVocal") }}
			</button>
			<button
				class="tmenu__item"
				role="menuitem"
				@click="run(() => doCreateStemRole('drums'))"
			>
				<i class="material-icons">graphic_eq</i
				>{{ t("library.menu.stems.createDrums") }}
			</button>
			<button
				class="tmenu__item"
				role="menuitem"
				@click="run(doExportStemToUsb)"
			>
				<i class="material-icons">usb</i
				>{{ t("library.menu.stems.exportStemUsb", { role: "vocal" }) }}
			</button>

			<div class="tmenu__sep"></div>

			<button
				class="tmenu__item tmenu__item--danger"
				role="menuitem"
				@click="doRemove"
			>
				<i class="material-icons">delete_outline</i
				>{{ t("library.menu.remove") }}
			</button>
		</div>
	</Teleport>
</template>

<style scoped>
/* menu contestuale: #282828, voci da 40px, icone piccole */
.tmenu {
	position: fixed;
	z-index: 60;
	width: 280px;
	padding: 4px;
	border-radius: 4px;
	background: var(--menu-bg);
	color: var(--foreground);
	box-shadow: var(--menu-shadow);
}
.tmenu__item.tmenu__item--danger:hover {
	color: #ef4444;
}
.tmenu__head {
	display: flex;
	flex-direction: column;
	margin: 0;
	padding: 8px 12px 10px;
	font-size: 0.875rem;
	line-height: 1.35;
}
.tmenu__head b {
	color: var(--foreground);
}
.tmenu__head span {
	font-size: 0.75rem;
	color: var(--muted-foreground);
}
.tmenu__item {
	display: flex;
	align-items: center;
	gap: 12px;
	width: 100%;
	height: 40px;
	padding: 0 8px 0 12px;
	border: 0;
	border-radius: 2px;
	background: none;
	color: inherit;
	font: inherit;
	font-size: 0.875rem;
	text-align: left;
	cursor: default;
}
.tmenu__item:hover,
.tmenu__item:focus-visible {
	background: var(--menu-hover);
	color: var(--foreground);
	outline: none;
}
.tmenu__item .material-icons {
	flex-shrink: 0;
	font-size: 18px;
	color: var(--muted-foreground);
}
.tmenu__item:hover .material-icons {
	color: var(--foreground);
}
.tmenu__fav {
	color: var(--primary-ink) !important;
}
.tmenu__sep {
	height: 1px;
	margin: 4px 0;
	background: var(--border-subtle);
}
</style>
