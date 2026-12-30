<script setup lang="ts">
/*
 * Ricerca nella Libreria, sempre a portata di mano in alto. Nelle pagine
 * Libreria e Stems filtra mentre si scrive; dalle altre apre la Libreria con Invio.
 */
import { goToSearch, libraryNav } from "@/utils/library-nav";
import { onBeforeUnmount, onMounted, ref } from "vue";
import { useI18n } from "vue-i18n";
import { useRoute } from "vue-router";

const { t } = useI18n();
const route = useRoute();
const input = ref<HTMLInputElement | null>(null);

function onEnter() {
	if (libraryNav.search && route.name !== "Stems") goToSearch();
}

function onShortcut(event: KeyboardEvent) {
	if (event.ctrlKey && event.key.toLowerCase() === "f") {
		event.preventDefault();
		input.value?.select();
	}
}

onMounted(() => document.addEventListener("keydown", onShortcut));
onBeforeUnmount(() => document.removeEventListener("keydown", onShortcut));
</script>

<template>
	<div id="search" role="search">
		<div class="search__icon" @click="input?.focus()">
			<i class="material-icons">search</i>
		</div>

		<input
			id="searchbar"
			ref="input"
			v-model="libraryNav.search"
			class="w-full"
			autocomplete="off"
			type="search"
			name="searchbar"
			:placeholder="t('library.searchPlaceholder')"
			:aria-label="t('library.searchPlaceholder')"
			@keyup.enter="onEnter"
		/>
	</div>
</template>

<style>
input[type="search"]::-webkit-search-cancel-button {
	-webkit-appearance: none;
	width: 28px;
	height: 28px;
	background-color: var(--foreground);
	-webkit-mask-image: url("data:image/svg+xml;charset=utf8,%3Csvg xmlns='http://www.w3.org/2000/svg' height='28' viewBox='0 0 24 24' width='28'%3E%%3Cpath fill='%23ffffff' d='M22 3H7c-.69 0-1.23.35-1.59.88L0 12l5.41 8.11c.36.53.9.89 1.59.89h15c1.1 0 2-.9 2-2V5c0-1.1-.9-2-2-2zm-3 12.59L17.59 17 14 13.41 10.41 17 9 15.59 12.59 12 9 8.41 10.41 7 14 10.59 17.59 7 19 8.41 15.41 12 19 15.59z'/%3E3Cpath d='M0 0h24v24H0z' fill='none'/%3E%3C/svg%3E");
	mask-image: url("data:image/svg+xml;charset=utf8,%3Csvg xmlns='http://www.w3.org/2000/svg' height='28' viewBox='0 0 24 24' width='28'%3E%%3Cpath fill='%23ffffff' d='M22 3H7c-.69 0-1.23.35-1.59.88L0 12l5.41 8.11c.36.53.9.89 1.59.89h15c1.1 0 2-.9 2-2V5c0-1.1-.9-2-2-2zm-3 12.59L17.59 17 14 13.41 10.41 17 9 15.59 12.59 12 9 8.41 10.41 7 14 10.59 17.59 7 19 8.41 15.41 12 19 15.59z'/%3E3Cpath d='M0 0h24v24H0z' fill='none'/%3E%3C/svg%3E");
}

.topbar #search {
	flex: 1;
	max-width: 480px;
	min-width: 0;
	height: 48px;
	background-color: var(--secondary-background);
	padding: 0 0.75rem;
	display: flex;
	align-items: center;
	gap: 0.5rem;
	border: 1px solid transparent;
	transition:
		background 150ms ease,
		box-shadow 150ms ease;
	border-radius: 500px;
	margin: 0;
	overflow: hidden;
}
.topbar #search:hover {
	background-color: var(--surface-hover);
	box-shadow: inset 0 0 0 1px
		color-mix(in srgb, var(--foreground) 12%, transparent);
}
.topbar #search .search__icon {
	display: flex;
	align-items: center;
	cursor: text;
}
.topbar #search .search__icon i {
	font-size: 26px;
	color: var(--muted-foreground);
	transition: color 150ms ease;
}
.topbar #search:hover .search__icon i,
.topbar #search:focus-within .search__icon i {
	color: var(--foreground);
}
.topbar #search .search__icon i::selection {
	background: none;
}
.topbar #search #searchbar {
	height: 100%;
	min-height: 0;
	line-height: normal;
	padding: 0;
	border: 0;
	border-radius: 0;
	box-shadow: none;
	background-color: transparent;
	color: var(--foreground);
	font-size: 1rem;
	font-family: inherit;
	font-weight: 400;
	margin-bottom: 0;
	text-overflow: ellipsis;
}
.topbar #search #searchbar::placeholder {
	color: var(--muted-foreground);
}
.topbar #search #searchbar:focus {
	outline: none;
	box-shadow: none;
}
.topbar #search #searchbar::-webkit-search-cancel-button {
	appearance: none;
	width: 28px;
	height: 28px;
	background-color: var(--foreground);
	mask-image: url("data:image/svg+xml;charset=utf8,%3Csvg xmlns='http://www.w3.org/2000/svg' height='28' viewBox='0 0 24 24' width='28'%3E%%3Cpath fill='%23ffffff' d='M22 3H7c-.69 0-1.23.35-1.59.88L0 12l5.41 8.11c.36.53.9.89 1.59.89h15c1.1 0 2-.9 2-2V5c0-1.1-.9-2-2-2zm-3 12.59L17.59 17 14 13.41 10.41 17 9 15.59 12.59 12 9 8.41 10.41 7 14 10.59 17.59 7 19 8.41 15.41 12 19 15.59z'/%3E3Cpath d='M0 0h24v24H0z' fill='none'/%3E%3C/svg%3E");
}
.topbar #search #searchbar:-webkit-autofill,
.topbar #search #searchbar:-webkit-autofill:hover,
.topbar #search #searchbar:-webkit-autofill:focus,
.topbar #search #searchbar:-webkit-autofill:active {
	box-shadow: 0 0 0 45px var(--secondary-background) inset !important;
}
.topbar #search:focus-within {
	background-color: var(--surface-hover);
	box-shadow: inset 0 0 0 2px var(--foreground);
}
.topbar #search:focus-within {
	border-color: transparent;
}
</style>
