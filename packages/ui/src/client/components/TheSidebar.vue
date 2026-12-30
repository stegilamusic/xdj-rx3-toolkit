<script setup lang="ts">
import { pinia } from "@/stores";
import { useAppInfoStore } from "@/stores/appInfo";
import { goToPlaylist, goToSection } from "@/utils/library-nav";
import {
	loadPlaylists,
	playlists,
	type Playlist,
} from "@/utils/library-playlists";
import { favorites } from "@/utils/library-favorites";
import { player } from "@/utils/library-player";
import { computed, onMounted, ref } from "vue";
import { useI18n } from "vue-i18n";
import { useRoute, useRouter } from "vue-router";

const { t } = useI18n();
const route = useRoute();
const router = useRouter();
const appInfoStore = useAppInfoStore(pinia);

const isSlim = computed(() => appInfoStore.hasSlimSidebar);
const isMobileSidebarOpen = computed(() => appInfoStore.isMobileSidebarOpen);

type Filter = "all" | "playlists" | "tools";
const filter = ref<Filter>("all");
/** voce della libreria aperta: "favorites", "tracks" o l'id di una playlist */
const activeKey = ref<string | number | null>(null);

/** playlist in ordine alfabetico */
const sortedPlaylists = computed(() =>
	[...playlists.list].sort((a, b) => a.name.localeCompare(b.name))
);

/** playlist in riproduzione: la coda del player coincide con i suoi brani */
const playingPlaylistId = computed(() => {
	if (!player.current || !player.queue.length) return null;
	const queued = new Set(player.queue.map((tr: any) => tr.path));
	const pl = playlists.list.find(
		(p) => p.paths.length === queued.size && p.paths.every((x) => queued.has(x))
	);
	return pl ? pl.id : null;
});

const favoritesCount = computed(() => favorites.size);

function cover(pl: Playlist) {
	return pl.cover_id ? `rx3-cover://covers/${pl.cover_id}` : null;
}

function close() {
	appInfoStore.closeMobileSidebar();
}

function toggleSlim() {
	appInfoStore.setSlimSidebar(!isSlim.value);
}

function setFilter(f: Filter) {
	filter.value = filter.value === f ? "all" : f;
}

function openPlaylist(pl: Playlist) {
	activeKey.value = pl.id;
	goToPlaylist(pl.id);
	close();
}

function openSection(section: string) {
	activeKey.value = section;
	goToSection(section);
	close();
}

function openRoute(name: string) {
	router.push({ name });
	close();
}

function isActive(key: string | number) {
	return route.name === "Library" && activeKey.value === key;
}

onMounted(() => {
	if (window.api) loadPlaylists().catch(() => {});
});
</script>

<template>
	<div v-if="isMobileSidebarOpen" class="sidebar-backdrop" @click="close"></div>

	<aside
		class="sidebar"
		:class="{
			'sidebar--slim': isSlim,
			'sidebar--mobile-open': isMobileSidebarOpen,
		}"
		aria-label="sidebar"
		role="navigation"
	>
		<!-- intestazione -->
		<header class="sidebar__header">
			<button
				class="sidebar__title"
				:title="isSlim ? t('sidebar.expand') : t('sidebar.collapse')"
				@click="toggleSlim"
			>
				<i class="material-icons sidebar__title-icon">{{
					isSlim ? "library_music" : "view_sidebar"
				}}</i>
				<span v-if="!isSlim">{{ t("sidebar.yourLibrary") }}</span>
			</button>
			<button
				class="sidebar__add"
				:title="t('sidebar.newPlaylist')"
				:aria-label="t('sidebar.newPlaylist')"
				@click="openSection('playlists')"
			>
				<i class="material-icons">add</i>
				<span v-if="!isSlim">{{ t("sidebar.create") }}</span>
			</button>
		</header>

		<!-- filtri a chip -->
		<div v-if="!isSlim" class="sidebar__chips">
			<button
				v-if="filter !== 'all'"
				class="sidebar__chip sidebar__chip--clear"
				aria-label="Reset"
				@click="filter = 'all'"
			>
				<i class="material-icons">close</i>
			</button>
			<button
				v-if="filter !== 'tools'"
				class="sidebar__chip"
				:class="{ 'is-active': filter === 'playlists' }"
				@click="setFilter('playlists')"
			>
				{{ t("sidebar.filterPlaylists") }}
			</button>
			<button
				v-if="filter !== 'playlists'"
				class="sidebar__chip"
				:class="{ 'is-active': filter === 'tools' }"
				@click="setFilter('tools')"
			>
				{{ t("sidebar.filterTools") }}
			</button>
		</div>

		<!-- elenco -->
		<div class="sidebar__list">
			<template v-if="filter !== 'tools'">
				<button
					class="sidebar__row"
					:class="{ 'is-active': isActive('favorites') }"
					:title="t('sidebar.favorites')"
					@click="openSection('favorites')"
				>
					<span class="sidebar__tile sidebar__tile--liked">
						<i class="material-icons">favorite</i>
					</span>
					<span class="sidebar__meta">
						<span class="sidebar__name">{{ t("sidebar.favorites") }}</span>
						<span class="sidebar__sub">
							<i class="material-icons sidebar__pin">push_pin</i>
							{{ t("sidebar.favoritesSub")
							}}<template v-if="favoritesCount">
								· {{ favoritesCount }}</template
							>
						</span>
					</span>
				</button>
			</template>

			<template v-if="filter !== 'playlists'">
				<button
					class="sidebar__row"
					:class="{ 'is-active': isActive('tracks') }"
					:title="t('sidebar.allTracks')"
					@click="openSection('tracks')"
				>
					<span class="sidebar__tile sidebar__tile--library">
						<i class="material-icons">library_music</i>
					</span>
					<span class="sidebar__meta">
						<span class="sidebar__name">{{ t("sidebar.allTracks") }}</span>
						<span class="sidebar__sub">{{ t("sidebar.yourLibrary") }}</span>
					</span>
				</button>

				<button
					class="sidebar__row"
					:class="{ 'is-active': route.name === 'Stems' }"
					:title="t('sidebar.stems')"
					@click="openRoute('Stems')"
				>
					<span class="sidebar__tile sidebar__tile--stems">
						<i class="material-icons">graphic_eq</i>
					</span>
					<span class="sidebar__meta">
						<span class="sidebar__name">Stems</span>
						<span class="sidebar__sub">{{ t("sidebar.stemsSub") }}</span>
					</span>
				</button>

				<button
					class="sidebar__row"
					:class="{ 'is-active': route.name === 'Mod' }"
					:title="t('modPage.title')"
					@click="openRoute('Mod')"
				>
					<span class="sidebar__tile sidebar__tile--mod">
						<i class="material-icons">usb</i>
					</span>
					<span class="sidebar__meta">
						<span class="sidebar__name">Mod</span>
						<span class="sidebar__sub">{{ t("sidebar.modSub") }}</span>
					</span>
				</button>
			</template>

			<template v-if="filter !== 'tools'">
				<button
					v-for="pl in sortedPlaylists"
					:key="pl.id"
					class="sidebar__row"
					:class="{
						'is-active': isActive(pl.id),
						'is-playing': playingPlaylistId === pl.id,
					}"
					:title="pl.name"
					@click="openPlaylist(pl)"
				>
					<span class="sidebar__tile">
						<img v-if="cover(pl)" :src="cover(pl)!" alt="" />
						<i v-else class="material-icons">music_note</i>
					</span>
					<span class="sidebar__meta">
						<span class="sidebar__name">{{ pl.name }}</span>
						<span class="sidebar__sub">{{
							t("sidebar.playlistSub", { count: pl.paths.length })
						}}</span>
					</span>
					<i
						v-if="playingPlaylistId === pl.id && player.playing && !isSlim"
						class="material-icons sidebar__now"
						>volume_up</i
					>
				</button>

				<div
					v-if="!isSlim && playlists.loaded && !playlists.list.length"
					class="sidebar__empty"
				>
					<p class="sidebar__empty-title">{{ t("sidebar.emptyTitle") }}</p>
					<p class="sidebar__empty-text">{{ t("sidebar.emptyText") }}</p>
					<button class="sidebar__empty-btn" @click="openSection('playlists')">
						{{ t("sidebar.newPlaylist") }}
					</button>
				</div>
			</template>
		</div>
	</aside>
</template>

<style scoped>
.sidebar-backdrop {
	position: fixed;
	inset: 0;
	z-index: 40;
	background: rgba(0, 0, 0, 0.5);
	display: none;
}

.sidebar {
	display: flex;
	flex-direction: column;
	width: 300px;
	flex-shrink: 0;
	min-height: 0;
	border-radius: var(--radius-panel);
	background: var(--sidebar-bg);
	color: var(--foreground);
	overflow: hidden;
	contain: layout style;
}
.sidebar--slim {
	width: 72px;
}

/* intestazione */
.sidebar__header {
	display: flex;
	align-items: center;
	justify-content: space-between;
	padding: 0.75rem 0.75rem 0.5rem 1rem;
	flex-shrink: 0;
}
/* barra compressa: icona libreria, sotto il "+" tondo, poi solo copertine */
.sidebar--slim .sidebar__header {
	flex-direction: column;
	justify-content: center;
	gap: 0.5rem;
	padding: 0.75rem 0 0.5rem;
}
.sidebar--slim .sidebar__add {
	width: 32px;
	height: 32px;
	padding: 0;
	justify-content: center;
	background: var(--secondary-background);
	color: var(--muted-foreground);
}
.sidebar--slim .sidebar__add:hover {
	background: var(--surface-hover);
	color: var(--foreground);
	transform: scale(1.04);
}
.sidebar__title {
	display: flex;
	align-items: center;
	gap: 0.75rem;
	height: 40px;
	padding: 0 0.5rem;
	margin-left: -0.5rem;
	border: none;
	background: none;
	color: var(--muted-foreground);
	font-size: 1rem;
	font-weight: 700;
	cursor: pointer;
	transition: color 100ms ease;
}
.sidebar__title:hover {
	color: var(--foreground);
}
.sidebar--slim .sidebar__title {
	margin: 0;
}
.sidebar__title-icon {
	font-size: 26px;
}
.sidebar__add {
	display: flex;
	align-items: center;
	gap: 0.375rem;
	height: 36px;
	padding: 0 1rem 0 0.625rem;
	border: none;
	border-radius: 9999px;
	background: var(--secondary-background);
	color: var(--foreground);
	font-size: 0.875rem;
	font-weight: 700;
	cursor: pointer;
	transition:
		background 100ms ease,
		color 100ms ease;
}
.sidebar__add .material-icons {
	font-size: 20px;
}
.sidebar__add:hover {
	background: var(--surface-hover);
}

/* chip */
.sidebar__chips {
	display: flex;
	gap: 0.5rem;
	padding: 0.25rem 1rem 0.5rem;
	flex-shrink: 0;
}
.sidebar__chip {
	height: 32px;
	padding: 0 0.75rem;
	border: none;
	border-radius: 9999px;
	background: var(--secondary-background);
	color: var(--foreground);
	font-size: 0.875rem;
	cursor: pointer;
	transition: background 100ms ease;
}
.sidebar__chip:hover {
	background: var(--surface-hover);
}
.sidebar__chip.is-active {
	background: var(--foreground);
	color: var(--main-background);
}
.sidebar__chip--clear {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 32px;
	padding: 0;
}
.sidebar__chip--clear .material-icons {
	font-size: 18px;
}

/* elenco */
.sidebar__list {
	flex: 1;
	min-height: 0;
	overflow-y: auto;
	overflow-x: hidden;
	padding: 0.25rem 0.5rem 0.5rem;
}
.sidebar__list::-webkit-scrollbar-thumb {
	background: transparent;
}
.sidebar__list:hover::-webkit-scrollbar-thumb {
	background: var(--scroll-thumb-hover);
}

.sidebar__row {
	display: flex;
	align-items: center;
	gap: 0.75rem;
	width: 100%;
	padding: 0.5rem;
	border: none;
	border-radius: 6px;
	background: transparent;
	color: var(--foreground);
	text-align: left;
	cursor: pointer;
	transition: background 100ms ease;
}
.sidebar__row:hover {
	background: var(--row-hover);
}
.sidebar__row.is-active {
	background: color-mix(in srgb, var(--foreground) 10%, transparent);
}
.sidebar__row.is-active:hover {
	background: color-mix(in srgb, var(--foreground) 14%, transparent);
}
/* verde = in riproduzione, sfondo = aperta */
.sidebar__row.is-playing .sidebar__name {
	color: var(--primary-ink);
}
.sidebar__now {
	margin-left: auto;
	padding-right: 0.25rem;
	font-size: 18px;
	color: var(--primary-ink);
}

/* cerca + ordinamento */
.sidebar--slim .sidebar__row {
	justify-content: center;
}

.sidebar__tile {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 48px;
	height: 48px;
	flex-shrink: 0;
	border-radius: 4px;
	overflow: hidden;
	background: var(--cover-placeholder);
	color: var(--muted-foreground);
}
.sidebar__tile img {
	width: 100%;
	height: 100%;
	object-fit: cover;
}
.sidebar__tile .material-icons {
	font-size: 24px;
}
.sidebar__tile--liked {
	background: linear-gradient(135deg, #450af5, #c4efd9);
	color: #fff;
}
.sidebar__tile--library {
	background: linear-gradient(135deg, #1e3264, #1ed760);
	color: #fff;
}
.sidebar__tile--stems {
	background: linear-gradient(135deg, #8d67ab, #e8115b);
	color: #fff;
}
.sidebar__tile--mod {
	background: linear-gradient(135deg, #2b2b2b, #0a84ff);
	color: #fff;
}

.sidebar__meta {
	display: flex;
	flex-direction: column;
	min-width: 0;
	gap: 2px;
}
.sidebar--slim .sidebar__meta {
	display: none;
}
.sidebar__name {
	overflow: hidden;
	font-size: 1rem;
	font-weight: 400;
	text-overflow: ellipsis;
	white-space: nowrap;
}
.sidebar__sub {
	display: block;
	overflow: hidden;
	font-size: 0.875rem;
	color: var(--muted-foreground);
	text-overflow: ellipsis;
	white-space: nowrap;
}
.sidebar__name::first-letter {
	text-transform: uppercase;
}
.sidebar__pin {
	margin-right: 0.25rem;
	vertical-align: -2px;
	font-size: 14px;
	color: var(--primary-ink);
	transform: rotate(45deg);
}

/* stato vuoto */
.sidebar__empty {
	margin: 0.5rem 0;
	padding: 1rem 1.25rem;
	border-radius: var(--radius-card);
	background: var(--secondary-background);
}
.sidebar__empty-title {
	margin: 0 0 0.5rem;
	font-weight: 700;
}
.sidebar__empty-text {
	margin: 0 0 1.25rem;
	font-size: 0.875rem;
}
.sidebar__empty-btn {
	height: 32px;
	padding: 0 1rem;
	border: none;
	border-radius: 9999px;
	background: var(--chip-active-bg);
	color: var(--chip-active-fg);
	font-size: 0.875rem;
	font-weight: 700;
	cursor: pointer;
	transition: transform 100ms ease;
}
.sidebar__empty-btn:hover {
	transform: scale(1.04);
}

@media (max-width: 767px) {
	.sidebar-backdrop {
		display: block;
	}
	.sidebar {
		position: fixed;
		left: 0;
		top: 0;
		bottom: 0;
		z-index: 50;
		width: 300px;
		border-radius: 0;
		transform: translateX(-100%);
		transition: transform 220ms cubic-bezier(0.4, 0, 0.2, 1);
	}
	.sidebar--mobile-open {
		transform: translateX(0);
	}
}
</style>
