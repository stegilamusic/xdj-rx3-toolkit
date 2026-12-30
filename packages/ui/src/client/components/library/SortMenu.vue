<script setup lang="ts">
/**
 * Menu di ordinamento della libreria: un pulsante con
 * il criterio attuale e l'icona elenco, che apre un menu "Ordina per" con la
 * spunta verde sulla voce scelta e, sotto, il verso (crescente/decrescente).
 */
import { computed, onBeforeUnmount, ref, watch } from "vue";
import { useI18n } from "vue-i18n";

interface Option {
	value: string;
	label: string;
}

const props = defineProps<{
	options: Option[];
	modelValue: string;
	dir: "asc" | "desc";
}>();
const emit = defineEmits<{
	(e: "update:modelValue", v: string): void;
	(e: "update:dir", v: "asc" | "desc"): void;
}>();

const { t } = useI18n();
const open = ref(false);
const root = ref<HTMLElement | null>(null);

const current = computed(
	() => props.options.find((o) => o.value === props.modelValue)?.label || ""
);

function pick(v: string) {
	emit("update:modelValue", v);
	open.value = false;
}
function pickDir(d: "asc" | "desc") {
	emit("update:dir", d);
	open.value = false;
}

function onDocDown(e: Event) {
	if (root.value && !root.value.contains(e.target as Node)) open.value = false;
}
function onKey(e: KeyboardEvent) {
	if (e.key === "Escape") open.value = false;
}
watch(open, (v) => {
	if (v) {
		document.addEventListener("pointerdown", onDocDown, true);
		document.addEventListener("keydown", onKey);
	} else {
		document.removeEventListener("pointerdown", onDocDown, true);
		document.removeEventListener("keydown", onKey);
	}
});
onBeforeUnmount(() => (open.value = false));
</script>

<template>
	<div ref="root" class="sort-menu">
		<button
			class="sort-menu__btn"
			:class="{ 'is-open': open }"
			:aria-expanded="open"
			aria-haspopup="menu"
			:title="t('library.sortBy')"
			@click="open = !open"
		>
			<span>{{ current }}</span>
			<i class="material-icons">{{ dir === "asc" ? "north" : "south" }}</i>
		</button>
		<div v-if="open" class="sort-menu__pop" role="menu">
			<p class="sort-menu__head">{{ t("library.sortBy") }}</p>
			<button
				v-for="o in options"
				:key="o.value"
				class="sort-menu__item"
				:class="{ 'is-active': o.value === modelValue }"
				role="menuitemradio"
				:aria-checked="o.value === modelValue"
				@click="pick(o.value)"
			>
				<span>{{ o.label }}</span>
				<i v-if="o.value === modelValue" class="material-icons">check</i>
			</button>
			<div class="sort-menu__sep"></div>
			<button
				v-for="d in ['asc', 'desc'] as const"
				:key="d"
				class="sort-menu__item"
				:class="{ 'is-active': d === dir }"
				role="menuitemradio"
				:aria-checked="d === dir"
				@click="pickDir(d)"
			>
				<span>{{
					d === "asc" ? t("library.sortAsc") : t("library.sortDesc")
				}}</span>
				<i v-if="d === dir" class="material-icons">check</i>
			</button>
		</div>
	</div>
</template>

<style scoped>
.sort-menu {
	position: relative;
	margin-left: auto;
}
.sort-menu__btn {
	display: inline-flex;
	align-items: center;
	gap: 6px;
	height: 32px;
	padding: 0 8px;
	border: 0;
	border-radius: 4px;
	background: transparent;
	color: var(--muted-foreground);
	font-size: 0.875rem;
	cursor: pointer;
	transition: color 150ms ease;
}
.sort-menu__btn:hover,
.sort-menu__btn.is-open {
	color: var(--foreground);
}
.sort-menu__btn .material-icons {
	font-size: 16px;
}
.sort-menu__pop {
	position: absolute;
	right: 0;
	top: calc(100% + 4px);
	z-index: 50;
	min-width: 200px;
	padding: 4px;
	border-radius: 4px;
	background: var(--menu-bg);
	box-shadow: var(--menu-shadow);
}
.sort-menu__head {
	margin: 0;
	padding: 12px 12px 6px;
	color: var(--muted-foreground);
	font-size: 0.6875rem;
	font-weight: 700;
	letter-spacing: 0.04em;
	text-transform: uppercase;
}
.sort-menu__item {
	display: flex;
	align-items: center;
	justify-content: space-between;
	width: 100%;
	height: 40px;
	padding: 0 8px 0 12px;
	border: 0;
	border-radius: 2px;
	background: transparent;
	color: var(--foreground);
	font-size: 0.875rem;
	text-align: left;
	cursor: pointer;
}
.sort-menu__item:hover {
	background: var(--menu-hover);
}
.sort-menu__item.is-active {
	color: var(--primary-ink);
}
.sort-menu__item .material-icons {
	font-size: 18px;
}
.sort-menu__sep {
	height: 1px;
	margin: 4px 0;
	background: var(--border-subtle);
}
</style>
