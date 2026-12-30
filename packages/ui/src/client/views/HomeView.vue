<script setup lang="ts">
import { artistPhoto } from "@/utils/artist-photos";
import { pruneRecents, recents, type RecentItem } from "@/utils/home-history";
import {
	homeArtistMixes,
	homeLibrary as library,
	homeLibraryLoaded as libraryLoaded,
	libCover,
	libCoverError,
	loadHomeLibrary,
	MIX_COLORS,
} from "@/utils/home-library";
import { type HomeMix } from "@/utils/home-mixes";
import {
	chooseLibraryFolder,
	libraryFolder,
	libraryScan,
	loadLibraryFolder,
} from "@/utils/library-background";
import { emitter } from "@/utils/emitter";
import {
	albumKeyOf,
	splitArtists,
	type LibTrack,
} from "@/utils/library-common";
import {
	goToAlbum,
	goToArtist,
	goToPlaylist,
	goToSection,
} from "@/utils/library-nav";
import { play } from "@/utils/library-player";
import {
	loadPlaylists,
	playlists,
	type Playlist,
} from "@/utils/library-playlists";
import { computed, onBeforeUnmount, onMounted, ref, watch } from "vue";
import { useI18n } from "vue-i18n";
import { useRouter } from "vue-router";

const router = useRouter();
const { t } = useI18n();

/**
 * Sfumatura colorata in alto: prende il colore della scorciatoia
 * sotto il mouse (per le playlist il colore medio della copertina).
 */
const DEFAULT_TINT = "#3e3271";
const TILE_TINTS: Record<string, string> = {
	liked: "#4c2fa8",
	library: "#1d6b4a",
	stems: "#8a2a63",
	mod: "#1b4d9a",
};
const tint = ref(DEFAULT_TINT);
const coverTints = new Map<string, string>();
function coverTint(img: HTMLImageElement | null) {
	if (!img?.complete || !img.naturalWidth) return null;
	const cached = coverTints.get(img.src);
	if (cached) return cached;
	try {
		const c = document.createElement("canvas");
		c.width = c.height = 8;
		const ctx = c.getContext("2d");
		if (!ctx) return null;
		ctx.drawImage(img, 0, 0, 8, 8);
		const d = ctx.getImageData(0, 0, 8, 8).data;
		let r = 0,
			g = 0,
			b = 0;
		for (let i = 0; i < d.length; i += 4) {
			r += d[i];
			g += d[i + 1];
			b += d[i + 2];
		}
		const n = d.length / 4;
		// un po' più scuro, così il testo bianco resta leggibile
		const hex = [r, g, b]
			.map((v) =>
				Math.round((v / n) * 0.75)
					.toString(16)
					.padStart(2, "0")
			)
			.join("");
		coverTints.set(img.src, `#${hex}`);
		return `#${hex}`;
	} catch {
		return null; // immagine non leggibile: resta il colore predefinito
	}
}
function hoverTile(item: QuickItem, e: MouseEvent) {
	if (item.tile) tint.value = TILE_TINTS[item.tile] || DEFAULT_TINT;
	else
		tint.value =
			coverTint((e.currentTarget as HTMLElement).querySelector("img")) ||
			"#4a4a4a";
}

/** sezioni aperte con "Mostra tutto" (altrimenti una sola riga di card) */
const expanded = ref(new Set<string>());
function toggleSection(key: string) {
	const next = new Set(expanded.value);
	if (next.has(key)) next.delete(key);
	else next.add(key);
	expanded.value = next;
}

const greeting = computed(() => {
	const h = new Date().getHours();
	if (h >= 5 && h < 13) return t("home.morning");
	if (h >= 13 && h < 18) return t("home.afternoon");
	return t("home.evening");
});

const recentPlaylists = computed(() =>
	[...playlists.list].sort((a, b) => (b.updated_at || 0) - (a.updated_at || 0))
);

interface QuickItem {
	key: string;
	label: string;
	icon?: string;
	tile?: string;
	cover?: string | null;
	go: () => void;
}

function playlistCover(pl: Playlist) {
	return pl.cover_id ? `rx3-cover://covers/${pl.cover_id}` : null;
}

const quickItems = computed<QuickItem[]>(() => {
	const items: QuickItem[] = [
		{
			key: "favorites",
			label: t("sidebar.favorites"),
			icon: "favorite",
			tile: "liked",
			go: () => goToSection("favorites"),
		},
		{
			key: "tracks",
			label: t("sidebar.allTracks"),
			icon: "library_music",
			tile: "library",
			go: () => goToSection("tracks"),
		},
		{
			key: "stems",
			label: "Stems",
			icon: "graphic_eq",
			tile: "stems",
			go: () => router.push({ name: "Stems" }),
		},
		{
			key: "mod",
			label: "Mod",
			icon: "usb",
			tile: "mod",
			go: () => router.push({ name: "Mod" }),
		},
	];
	// sotto le quattro scorciatoie fisse, le playlist modificate di recente
	for (const pl of recentPlaylists.value.slice(0, 4)) {
		items.push({
			key: `pl-${pl.id}`,
			label: pl.name,
			icon: "music_note",
			cover: playlistCover(pl),
			go: () => goToPlaylist(pl.id),
		});
	}
	return items;
});

/** immagini dei "Recenti" che non si caricano più (es. file spostato) */
const brokenImages = ref(new Set<string>());
function markBroken(src?: string | null) {
	if (src) brokenImages.value = new Set(brokenImages.value).add(src);
}

// ---------- Libreria: mix degli artisti ----------
const favoriteMixes = homeArtistMixes;
function openMix(mix: HomeMix) {
	router.push({ name: "HomeMix", params: { key: mix.key } });
}
function playMix(mix: HomeMix) {
	if (mix.tracks.length)
		play(mix.tracks[0] as LibTrack, mix.tracks as LibTrack[]);
}
function mixLine(mix: HomeMix) {
	return `${mix.artists.join(", ")} ${t("home.mixes.andMore")}`;
}

// ---------- Recenti: pagine aperte di recente ----------
const recentItems = computed(() => recents.value.slice(0, 12));
/**
 * Pulizia automatica dei Recenti: via le playlist eliminate e gli album o gli
 * artisti che non sono più nella Libreria (file spostati o cancellati).
 */
watch(
	[libraryLoaded, () => playlists.loaded, () => playlists.list.length],
	() => {
		const albums = new Set(library.value.map((tr) => albumKeyOf(tr)));
		const artists = new Set(
			library.value.flatMap((tr) =>
				splitArtists(tr.artist).map((a) => a.toLowerCase())
			)
		);
		pruneRecents((r) => {
			if (r.kind === "playlist" && playlists.loaded)
				return playlists.list.some((p) => String(p.id) === r.id);
			if (r.kind === "album" && libraryLoaded.value) return albums.has(r.id);
			if (r.kind === "artist" && libraryLoaded.value)
				return artists.has(r.id.toLowerCase());
			return true;
		});
	}
);
/** immagine di un "Recente": per gli artisti vale prima la foto scelta dall'utente */
function recentImage(r: RecentItem) {
	return (r.kind === "artist" && artistPhoto(r.title)) || r.image || null;
}
function recentSub(r: RecentItem) {
	return [t(`home.kind.${r.kind}`), r.sub].filter(Boolean).join(" · ");
}
const RECENT_ICONS = {
	artist: "person",
	album: "album",
	playlist: "queue_music",
};
function openRecent(r: RecentItem) {
	if (r.kind === "playlist") return goToPlaylist(Number(r.id));
	if (r.kind === "album")
		return goToAlbum({ album: r.album, folder: r.folder });
	return goToArtist(r.id);
}

/** la cartella è stata scelta o i file sono cambiati */
const reload = () => void loadHomeLibrary(true);

/** senza una cartella la Home guida alla scelta; prima di saperlo non mostra nulla */
const folderKnown = ref(false);
onMounted(async () => {
	emitter.on("library:changed", reload);
	await loadLibraryFolder();
	folderKnown.value = true;
	if (window.api) loadPlaylists().catch(() => {});
	reload();
});
onBeforeUnmount(() => emitter.off("library:changed", reload));
</script>

<template>
	<div id="home_tab" class="home" :style="{ '--home-tint': tint }">
		<h1 class="home__greeting">{{ greeting }}</h1>

		<!-- primo avvio: la musica si trova nella cartella che sceglie l'utente -->
		<div v-if="folderKnown && !libraryFolder" class="home__welcome">
			<i class="material-icons home__welcome-icon">library_music</i>
			<div class="home__welcome-text">
				<h2>{{ t("home.welcome.title") }}</h2>
				<p>{{ t("home.welcome.text") }}</p>
			</div>
			<button
				class="btn btn-primary home__welcome-btn"
				:disabled="libraryScan.running"
				@click="chooseLibraryFolder"
			>
				{{ t("library.chooseFolder") }}
			</button>
		</div>

		<!-- accesso rapido -->
		<div class="home__quick-grid">
			<button
				v-for="item in quickItems"
				:key="item.key"
				class="home__quick-item"
				:title="item.label"
				@click="item.go()"
				@mouseenter="hoverTile(item, $event)"
				@mouseleave="tint = DEFAULT_TINT"
			>
				<span
					class="home__quick-thumb"
					:class="item.tile && `home__quick-thumb--${item.tile}`"
				>
					<img v-if="item.cover" :src="item.cover" alt="" />
					<i v-else class="material-icons">{{ item.icon }}</i>
				</span>
				<span class="home__quick-label">{{ item.label }}</span>
			</button>
		</div>

		<!-- playlist della libreria -->
		<section v-if="recentPlaylists.length" class="home__section">
			<div class="home__section-head">
				<div class="min-w-0">
					<h2 class="home__section-title">
						{{ t("home.sections.yourPlaylists") }}
					</h2>
				</div>
				<button class="home__show-all" @click="toggleSection('yourPlaylists')">
					{{
						expanded.has("yourPlaylists")
							? t("home.showLess")
							: t("home.showAll")
					}}
				</button>
			</div>
			<div
				class="sp-card-grid"
				:class="{ 'sp-card-grid--row': !expanded.has('yourPlaylists') }"
			>
				<div
					v-for="pl in recentPlaylists"
					:key="pl.id"
					role="link"
					tabindex="0"
					class="sp-card"
					@click="goToPlaylist(pl.id)"
					@keypress.enter="goToPlaylist(pl.id)"
				>
					<div class="sp-card__cover">
						<img v-if="playlistCover(pl)" :src="playlistCover(pl)!" alt="" />
						<i v-else class="material-icons">queue_music</i>
						<button
							class="play-fab sp-card__fab"
							:aria-label="pl.name"
							@click.stop="goToPlaylist(pl.id)"
						>
							<i class="material-icons">play_arrow</i>
						</button>
					</div>
					<p class="sp-card__title">{{ pl.name }}</p>
					<p class="sp-card__sub">
						{{ t("sidebar.playlistSub", { count: pl.paths.length }) }}
					</p>
				</div>
			</div>
		</section>

		<!-- un mix per ciascuno degli artisti con più brani -->
		<section v-if="favoriteMixes.length" class="home__section">
			<div class="home__section-head">
				<div class="min-w-0">
					<h2 class="home__section-title">
						{{ t("home.sections.favoriteMixes") }}
					</h2>
				</div>
				<button class="home__show-all" @click="toggleSection('favMixes')">
					{{
						expanded.has("favMixes") ? t("home.showLess") : t("home.showAll")
					}}
				</button>
			</div>
			<div
				class="sp-card-grid"
				:class="{ 'sp-card-grid--row': !expanded.has('favMixes') }"
			>
				<div
					v-for="(mix, i) in favoriteMixes"
					:key="mix.key"
					role="button"
					tabindex="0"
					class="sp-card"
					@click="openMix(mix)"
					@keypress.enter="openMix(mix)"
				>
					<div
						class="sp-card__cover home__mix"
						:style="{ '--mix-color': MIX_COLORS[i % MIX_COLORS.length] }"
					>
						<img v-if="mix.photo" :src="mix.photo" alt="" loading="lazy" />
						<div v-else-if="mix.covers.length >= 4" class="home__mix-mosaic">
							<template v-for="c in mix.covers" :key="c">
								<img
									v-if="libCover(c)"
									:src="libCover(c)!"
									alt=""
									@error="libCoverError(c)"
								/>
								<span v-else></span>
							</template>
						</div>
						<img
							v-else-if="libCover(mix.covers[0])"
							:src="libCover(mix.covers[0])!"
							alt=""
							loading="lazy"
							@error="libCoverError(mix.covers[0])"
						/>
						<i v-else class="material-icons">queue_music</i>
						<span class="home__mix-band">
							<span class="home__mix-label">{{ mix.label }}</span>
						</span>
						<button
							class="play-fab sp-card__fab"
							:aria-label="t('home.mixes.play')"
							@click.stop="playMix(mix)"
						>
							<i class="material-icons">play_arrow</i>
						</button>
					</div>
					<p class="sp-card__sub">{{ mixLine(mix) }}</p>
				</div>
			</div>
		</section>

		<!-- recenti: artisti, album e playlist aperti di recente -->
		<section v-if="recentItems.length" class="home__section">
			<div class="home__section-head">
				<div class="min-w-0">
					<h2 class="home__section-title">{{ t("home.sections.recents") }}</h2>
				</div>
				<button class="home__show-all" @click="toggleSection('recents')">
					{{ expanded.has("recents") ? t("home.showLess") : t("home.showAll") }}
				</button>
			</div>
			<div
				class="sp-card-grid"
				:class="{ 'sp-card-grid--row': !expanded.has('recents') }"
			>
				<div
					v-for="r in recentItems"
					:key="r.kind + r.id"
					role="link"
					tabindex="0"
					class="sp-card"
					@click="openRecent(r)"
					@keypress.enter="openRecent(r)"
				>
					<div
						class="sp-card__cover"
						:class="{ 'sp-card__cover--round': r.kind === 'artist' }"
					>
						<img
							v-if="recentImage(r) && !brokenImages.has(recentImage(r)!)"
							:src="recentImage(r)!"
							alt=""
							loading="lazy"
							@error="markBroken(recentImage(r))"
						/>
						<i v-else class="material-icons">{{ RECENT_ICONS[r.kind] }}</i>
					</div>
					<p class="sp-card__title">{{ r.title }}</p>
					<p class="sp-card__sub">{{ recentSub(r) }}</p>
				</div>
			</div>
		</section>
	</div>
</template>

<style scoped>
@property --home-tint {
	syntax: "<color>";
	inherits: true;
	initial-value: #3e3271;
}
.home {
	position: relative;
	isolation: isolate;
	transition: --home-tint 600ms ease;
}
/* sfumatura in alto che segue la scorciatoia sotto il mouse */
.home::before {
	content: "";
	position: absolute;
	inset: -1.5rem -1.5rem auto;
	z-index: -1;
	height: 332px;
	background: linear-gradient(
		180deg,
		color-mix(in srgb, var(--home-tint) 60%, transparent) 0%,
		transparent 100%
	);
	pointer-events: none;
}
.home__greeting {
	margin: 0 0 1.5rem;
	font-size: 2rem;
	font-weight: 800;
	letter-spacing: -0.02em;
}

/* accesso rapido */
.home__quick-grid {
	display: grid;
	grid-template-columns: repeat(4, minmax(0, 1fr));
	gap: 0.75rem;
	margin-bottom: 2.5rem;
}
@media (max-width: 1100px) {
	.home__quick-grid {
		grid-template-columns: repeat(2, minmax(0, 1fr));
	}
}
.home__quick-item {
	display: flex;
	align-items: center;
	gap: 1rem;
	height: 64px;
	padding: 0;
	overflow: hidden;
	border: none;
	border-radius: 4px;
	background: var(--chip-bg);
	color: var(--foreground);
	text-align: left;
	cursor: pointer;
	transition: background 200ms ease;
}
.home__quick-item:hover {
	background: color-mix(in srgb, var(--foreground) 16%, transparent);
}
.home__quick-thumb {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 64px;
	height: 64px;
	flex-shrink: 0;
	background: var(--cover-placeholder);
	color: var(--muted-foreground);
	box-shadow: var(--cover-shadow);
}
.home__quick-thumb img {
	width: 100%;
	height: 100%;
	object-fit: cover;
}
.home__quick-thumb .material-icons {
	font-size: 30px;
}
.home__quick-thumb--liked {
	background: linear-gradient(135deg, #450af5, #c4efd9);
	color: #fff;
}
.home__quick-thumb--library {
	background: linear-gradient(135deg, #1e3264, #1ed760);
	color: #fff;
}
.home__quick-thumb--stems {
	background: linear-gradient(135deg, #8d67ab, #e8115b);
	color: #fff;
}
.home__quick-thumb--mod {
	background: linear-gradient(135deg, #0d73ec, #8c1932);
	color: #fff;
}
.home__quick-label::first-letter {
	text-transform: uppercase;
}
.home__quick-label {
	overflow: hidden;
	padding-right: 0.75rem;
	font-size: 1rem;
	font-weight: 700;
	text-overflow: ellipsis;
	white-space: nowrap;
}

/* primo avvio */
.home__welcome {
	display: flex;
	align-items: center;
	gap: 1.25rem;
	margin-bottom: 2.5rem;
	padding: 1.5rem;
	border-radius: var(--radius-card);
	background: var(--surface);
}
.home__welcome-icon {
	flex-shrink: 0;
	font-size: 40px;
	color: var(--primary-ink);
}
.home__welcome-text {
	flex: 1;
	min-width: 0;
}
.home__welcome-text h2 {
	margin: 0 0 0.25rem;
	font-size: 1.25rem;
	font-weight: 700;
}
.home__welcome-text p {
	margin: 0;
	color: var(--muted-foreground);
}
.home__welcome-btn {
	flex-shrink: 0;
	white-space: nowrap;
}

/* sezioni a card */
.home__section {
	margin-bottom: 2.5rem;
}
.home__section-head {
	display: flex;
	align-items: flex-end;
	justify-content: space-between;
	gap: 1rem;
	margin-bottom: 0.5rem;
}
.home__section-title {
	margin: 0;
	font-size: 1.5rem;
	font-weight: 700;
	letter-spacing: -0.01em;
}
.home__show-all {
	flex-shrink: 0;
	padding: 0;
	border: none;
	background: none;
	color: var(--muted-foreground);
	font-size: 0.875rem;
	font-weight: 700;
	cursor: pointer;
}
.home__show-all:hover {
	color: var(--foreground);
	text-decoration: underline;
}
/* copertine dei mix: foto o mosaico, con la fascia colorata del nome */
.home__mix {
	overflow: hidden;
}
.home__mix-mosaic {
	display: grid;
	grid-template-columns: 1fr 1fr;
	width: 100%;
	height: 100%;
}
.home__mix-mosaic img {
	width: 100%;
	height: 100%;
	object-fit: cover;
	border-radius: 0;
}
.home__mix-band {
	position: absolute;
	inset: auto 0 10%;
	display: flex;
	align-items: center;
	justify-content: space-between;
	gap: 0.5rem;
	padding: 0 0.5rem 0 0;
	pointer-events: none;
}
.home__mix-label {
	overflow: hidden;
	padding: 0.125rem 0.5rem;
	background: var(--mix-color);
	color: #000;
	font-weight: 700;
	white-space: nowrap;
	text-overflow: ellipsis;
}
.home__mix-label {
	font-size: 0.9375rem;
}
</style>
