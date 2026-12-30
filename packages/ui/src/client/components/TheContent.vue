<script setup lang="ts">
import { ref } from "vue";
import { useRouter } from "vue-router";

const content = ref<HTMLElement | null>(null);

// ogni pagina si apre dall'inizio
useRouter().afterEach(() => content.value?.scrollTo(0, 0));
</script>

<template>
	<main id="content" ref="content" aria-label="main content">
		<div id="container">
			<router-view v-slot="{ Component, route }">
				<Transition name="page" mode="out-in">
					<component :is="Component" :key="route.fullPath" />
				</Transition>
			</router-view>
		</div>
	</main>
</template>

<style>
/* ── container: full-width, nessun max-width ── */
#container {
	width: 100%;
	max-width: none;
	padding: 1.5rem 1.5rem 2rem;
	transform: scale(1);
}

main#content {
	flex: 1;
	min-height: 0;
	width: 100%;
	background-color: var(--main-background);
	overflow-y: auto;
	overflow-x: hidden;
	transform: translateZ(0);
}

/* Transizione pagina leggera */
.page-enter-active,
.page-leave-active {
	transition:
		opacity 100ms ease,
		transform 100ms ease;
}
.page-enter-from {
	opacity: 0;
	transform: translateY(6px);
}
.page-leave-to {
	opacity: 0;
	transform: translateY(-4px);
}

main#content::-webkit-scrollbar {
	width: 12px;
}
main#content::-webkit-scrollbar-track {
	background: transparent;
}
main#content::-webkit-scrollbar-thumb {
	background: rgba(255, 255, 255, 0);
	border: 3px solid transparent;
	background-clip: padding-box;
	border-radius: 6px;
}
main#content:hover::-webkit-scrollbar-thumb {
	background-color: var(--scroll-thumb-hover);
}
</style>
