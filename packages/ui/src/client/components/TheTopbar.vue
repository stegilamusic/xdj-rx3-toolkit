<script setup lang="ts">
import TheSearchBar from "@/components/TheSearchBar.vue";
import { pinia } from "@/stores";
import { useAppInfoStore } from "@/stores/appInfo";
import { goBack } from "@/utils/back-nav";
import { useI18n } from "vue-i18n";
import { useRoute } from "vue-router";

const { t } = useI18n();
const route = useRoute();
const appInfoStore = useAppInfoStore(pinia);
</script>

<template>
	<header class="topbar">
		<div class="topbar__left">
			<button
				class="topbar__round topbar__hamburger"
				:aria-label="t('sidebar.toggle')"
				@click="appInfoStore.toggleMobileSidebar()"
			>
				<i class="material-icons">menu</i>
			</button>
			<button
				class="topbar__arrow"
				:aria-label="t('globals.back')"
				@click="goBack()"
			>
				<i class="material-icons">chevron_left</i>
			</button>
			<button
				class="topbar__arrow"
				:aria-label="t('globals.forward')"
				@click="$router.forward()"
			>
				<i class="material-icons">chevron_right</i>
			</button>
		</div>

		<div class="topbar__center">
			<router-link
				:to="{ name: 'Home' }"
				class="topbar__round topbar__home"
				:class="{ 'is-active': route.name === 'Home' }"
				:aria-label="t('sidebar.home')"
				:title="t('sidebar.home')"
			>
				<i class="material-icons">home</i>
			</router-link>
			<TheSearchBar />
		</div>

		<div class="topbar__right">
			<router-link
				:to="{ name: 'Settings' }"
				class="topbar__icon"
				:title="t('sidebar.settings')"
				:aria-label="t('sidebar.settings')"
			>
				<i class="material-icons">settings</i>
			</router-link>
			<router-link
				:to="{ name: 'About' }"
				class="topbar__icon"
				:title="t('sidebar.about')"
				:aria-label="t('sidebar.about')"
			>
				<i class="material-icons">info</i>
			</router-link>
		</div>
	</header>
</template>

<style scoped>
.topbar {
	display: grid;
	grid-template-columns: minmax(0, 1fr) minmax(0, 2.2fr) minmax(0, 1fr);
	align-items: center;
	gap: 0.5rem;
	height: var(--topbar-height);
	padding: 0 1rem;
	background: var(--app-background);
	flex-shrink: 0;
	-webkit-app-region: drag;
}
.topbar a,
.topbar button,
.topbar :deep(input) {
	-webkit-app-region: no-drag;
}
.topbar__left,
.topbar__right {
	display: flex;
	align-items: center;
	gap: 0.5rem;
	min-width: 0;
}
.topbar__right {
	justify-content: flex-end;
}
.topbar__center {
	display: flex;
	align-items: center;
	justify-content: center;
	gap: 0.5rem;
	min-width: 0;
}

.topbar__arrow {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 32px;
	height: 32px;
	border: none;
	border-radius: 50%;
	background: transparent;
	color: var(--muted-foreground);
	cursor: pointer;
	transition:
		color 100ms ease,
		transform 100ms ease;
}
.topbar__arrow:hover {
	color: var(--foreground);
	transform: scale(1.06);
}
.topbar__arrow .material-icons {
	font-size: 28px;
}

.topbar__round {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 48px;
	height: 48px;
	flex-shrink: 0;
	border: none;
	border-radius: 50%;
	background: var(--secondary-background);
	color: var(--muted-foreground);
	cursor: pointer;
	text-decoration: none;
	transition:
		background 100ms ease,
		color 100ms ease,
		transform 100ms ease;
}
.topbar__round:hover {
	background: var(--surface-hover);
	color: var(--foreground);
	transform: scale(1.04);
}
.topbar__home.is-active {
	color: var(--foreground);
}
.topbar__round .material-icons {
	font-size: 26px;
}
.topbar__hamburger {
	display: none;
	width: 40px;
	height: 40px;
}

.topbar__icon {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 32px;
	height: 32px;
	color: var(--muted-foreground);
	text-decoration: none;
	transition:
		color 100ms ease,
		transform 100ms ease;
}
.topbar__icon:hover {
	color: var(--foreground);
	transform: scale(1.06);
}

.topbar__icon.router-link-active {
	color: var(--foreground);
}

@media (max-width: 767px) {
	.topbar {
		grid-template-columns: auto minmax(0, 1fr);
		padding: 0 0.5rem;
	}
	.topbar__hamburger {
		display: flex;
	}
	.topbar__arrow,
	.topbar__home,
	.topbar__right {
		display: none;
	}
}
</style>
