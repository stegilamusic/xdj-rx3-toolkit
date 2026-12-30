<script setup lang="ts">
import { toast } from "@/utils/toasts";
import {
	addToPlaylist,
	createPlaylist,
	playlistMenu,
	playlists,
} from "@/utils/library-playlists";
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

const creating = ref(false);
const newName = ref("");
const input = ref<HTMLInputElement | null>(null);
const menu = ref<HTMLElement | null>(null);

watch(
	() => playlistMenu.open,
	(open) => {
		if (!open) {
			creating.value = false;
			newName.value = "";
		}
	}
);

// il menu resta dentro la finestra
const style = computed(() => {
	const w = 260;
	const h = 320;
	const left = Math.min(playlistMenu.x, window.innerWidth - w - 8);
	const top =
		playlistMenu.y + h > window.innerHeight
			? Math.max(8, playlistMenu.y - h - 40)
			: playlistMenu.y;
	return { left: Math.max(8, left) + "px", top: top + "px" };
});

function close() {
	playlistMenu.open = false;
}

async function add(id: number, name: string) {
	const pl = playlists.list.find((p) => p.id === id);
	const already = pl
		? playlistMenu.paths.filter((p) => pl.paths.includes(p)).length
		: 0;
	try {
		await addToPlaylist(id, playlistMenu.paths);
		const added = playlistMenu.paths.length - already;
		toast(
			added > 0
				? t("library.playlists.added", { count: added, name })
				: t("library.playlists.alreadyIn", { name }),
			"playlist_add_check"
		);
	} catch (e: any) {
		toast(e.message, "error");
	}
	close();
}

async function startCreate() {
	creating.value = true;
	await nextTick();
	input.value?.focus();
}

async function confirmCreate() {
	const name = newName.value.trim();
	if (!name) return;
	try {
		await createPlaylist(name, playlistMenu.paths);
		toast(
			t("library.playlists.createdWith", {
				count: playlistMenu.paths.length,
				name,
			}),
			"playlist_add_check"
		);
	} catch (e: any) {
		toast(e.message, "error");
	}
	close();
}

function onDocClick(e: MouseEvent) {
	if (playlistMenu.open && menu.value && !menu.value.contains(e.target as Node))
		close();
}
function onKey(e: KeyboardEvent) {
	if (e.key === "Escape") close();
}
onMounted(() => {
	document.addEventListener("mousedown", onDocClick, true);
	window.addEventListener("keydown", onKey);
});
onBeforeUnmount(() => {
	document.removeEventListener("mousedown", onDocClick, true);
	window.removeEventListener("keydown", onKey);
});
</script>

<template>
	<Teleport to="body">
		<div
			v-if="playlistMenu.open"
			ref="menu"
			class="plmenu"
			:style="style"
			role="menu"
		>
			<p class="plmenu__title">
				{{
					playlistMenu.paths.length === 1
						? t("library.playlists.addOne")
						: t("library.playlists.addTo", { count: playlistMenu.paths.length })
				}}
			</p>
			<div class="plmenu__list">
				<button
					v-for="pl in playlists.list"
					:key="pl.id"
					class="plmenu__item"
					@click="add(pl.id, pl.name)"
				>
					<i class="material-icons">queue_music</i>
					<span class="truncate">{{ pl.name }}</span>
					<span class="plmenu__count">{{ pl.paths.length }}</span>
				</button>
				<p v-if="!playlists.list.length" class="plmenu__empty">
					{{ t("library.playlists.none") }}
				</p>
			</div>
			<div class="plmenu__new">
				<button
					v-if="!creating"
					class="plmenu__item plmenu__item--new"
					@click="startCreate"
				>
					<i class="material-icons">add</i>
					{{ t("library.playlists.new") }}
				</button>
				<form v-else class="flex gap-2" @submit.prevent="confirmCreate">
					<input
						ref="input"
						v-model="newName"
						type="text"
						:placeholder="t('library.playlists.namePlaceholder')"
					/>
					<button
						class="btn btn-primary"
						type="submit"
						:disabled="!newName.trim()"
					>
						OK
					</button>
				</form>
			</div>
		</div>
	</Teleport>
</template>

<style scoped>
.plmenu {
	position: fixed;
	z-index: 60;
	width: 260px;
	padding: 0.5rem;
	border-radius: 6px;
	background: var(--menu-bg);
	color: var(--foreground);
	box-shadow: var(--menu-shadow);
}
.plmenu__title {
	margin: 0.25rem 0.5rem 0.5rem;
	font-size: 0.75rem;
	font-weight: 700;
	text-transform: uppercase;
	letter-spacing: 0.05em;
	opacity: 0.7;
}
.plmenu__list {
	max-height: 220px;
	overflow-y: auto;
}
.plmenu__item {
	display: flex;
	align-items: center;
	gap: 0.5rem;
	width: 100%;
	padding: 0.45rem 0.5rem;
	border: 0;
	border-radius: 4px;
	background: none;
	color: inherit;
	font: inherit;
	text-align: left;
	cursor: pointer;
}
.plmenu__item:hover {
	background: var(--table-highlight);
}
.plmenu__item .material-icons {
	font-size: 20px;
	opacity: 0.8;
}
.plmenu__count {
	margin-left: auto;
	font-size: 0.75rem;
	opacity: 0.6;
}
.plmenu__empty {
	margin: 0.25rem 0.5rem;
	font-size: 0.85rem;
	opacity: 0.6;
}
.plmenu__new {
	margin-top: 0.25rem;
	padding-top: 0.25rem;
	border-top: 1px solid var(--table-highlight);
}
.plmenu__item--new {
	color: var(--primary-ink);
	font-weight: 700;
}
.plmenu__new input {
	min-height: 2.25rem;
	line-height: 2.25rem;
	background: var(--main-background);
}
.plmenu__new .btn {
	height: 2.25rem;
}
</style>
