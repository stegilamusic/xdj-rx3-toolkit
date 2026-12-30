<script setup lang="ts">
/**
 * Pre-ascolto di un brano con o senza i suoi stems: waveform a 3 bande in
 * stile console (bassi blu, medi arancio, alti bianchi), o nel colore dello
 * stem quando se ne sente uno solo. Sopra la vista
 * ingrandita che scorre sotto la testina fissa al centro (trascinala per
 * spostarti), sotto la panoramica di tutto il brano (clic per saltare).
 * Confronto A/B fra il file originale e gli stems, un interruttore per
 * ogni stem (Maiusc+clic = solo) e scorciatoie da tastiera.
 */
import {
	computed,
	onBeforeUnmount,
	onMounted,
	reactive,
	ref,
	watch,
} from "vue";
import { useI18n } from "vue-i18n";
import StemIcon from "@/components/icons/StemIcon.vue";
import { player, toggle as toggleLibraryPlayer } from "@/utils/library-player";
import {
	type Bands,
	type LoadedStems,
	type StemRole,
	type Toggles,
	StemPlayer,
	computeBands,
	gainsFor,
	loadStems,
} from "@/utils/stem-mixer";

interface Track {
	id: number;
	title: string;
	artist: string;
}

const props = defineProps<{ track: Track; cover: string | null }>();
const emit = defineEmits<{ (e: "close"): void }>();
const { t } = useI18n();

const state = ref<"loading" | "ready" | "error">("loading");
const loaded = ref<LoadedStems | null>(null);
const on = reactive<Toggles>({ vocals: true, instrumental: true, drums: true });
/** A/B: "original" fa sentire il file vero, "stems" la combinazione scelta */
const mode = ref<"stems" | "original">("stems");
const hasOriginal = computed(() => !!loaded.value?.buffers.original);
const playing = ref(false);
const position = ref(0);
const bands = ref<Bands | null>(null);
/** riferimento di ogni banda preso dal brano intero: spegnendo uno stem la
 *  waveform si abbassa davvero invece di ri-scalarsi */
let refs = { low: 1, mid: 1, high: 1 };

let mixer: StemPlayer | null = null;
let abort: AbortController | null = null;
let raf = 0;
const bandCache = new Map<string, Bands>();

const roles = computed(() => loaded.value?.roles || []);
/** l'unico stem che si sente, se ce n'è uno solo acceso */
const onlyStem = computed(() => {
	// con un solo stem in tutto, tenerlo acceso fa sentire il brano intero
	if (mode.value === "original" || roles.value.length < 2) return null;
	const active = roles.value.filter((r) => on[r]);
	return active.length === 1 ? active[0] : null;
});
/** stem a cui appartiene la waveform disegnata: ne dà il colore */
let waveStem: StemRole | null = null;

/** guadagni di ogni sorgente per lo stato attuale (A/B + interruttori) */
function currentGains(l: LoadedStems) {
	if (mode.value === "original" && l.buffers.original) return { original: 1 };
	return gainsFor(l, { ...on });
}

function fmt(s: number) {
	const m = Math.floor(s / 60);
	return `${m}:${String(Math.floor(s % 60)).padStart(2, "0")}`;
}

function pct(arr: Float32Array, p: number) {
	const s = Array.from(arr).sort((a, b) => a - b);
	return s[Math.floor((s.length - 1) * p)] || 1;
}

async function bandsFor(key: string) {
	if (!loaded.value) return null;
	const hit = bandCache.get(key);
	if (hit) return hit;
	const b = await computeBands(loaded.value, currentGains(loaded.value));
	bandCache.set(key, b);
	return b;
}

async function load() {
	cleanup();
	state.value = "loading";
	bands.value = null;
	bandCache.clear();
	position.value = 0;
	Object.assign(on, { vocals: true, instrumental: true, drums: true });
	mode.value = "stems";
	abort = new AbortController();
	const myAbort = abort;
	try {
		const l = await loadStems(props.track.id, myAbort.signal);
		if (myAbort.signal.aborted) return;
		loaded.value = l;
		mixer = new StemPlayer(l, currentGains(l));
		mixer.onEnded = () => {
			playing.value = false;
			position.value = 0;
		};
		state.value = "ready";
		const full = await bandsFor(stateKey());
		if (myAbort.signal.aborted || !full) return;
		refs = {
			low: pct(full.low, 0.98),
			mid: pct(full.mid, 0.98),
			high: pct(full.high, 0.98),
		};
		bands.value = full;
		waveStem = onlyStem.value;
		draw();
	} catch {
		if (!myAbort.signal.aborted) state.value = "error";
	}
}

function stateKey() {
	if (mode.value === "original") return "original";
	return `${+on.vocals}${+on.instrumental}${+on.drums}`;
}

async function togglePlay() {
	if (!mixer) return;
	if (mixer.playing) {
		mixer.pause();
		playing.value = false;
	} else {
		// una sola cosa alla volta: mette in pausa il player della libreria
		if (player.playing) toggleLibraryPlayer();
		await mixer.play();
		playing.value = true;
		tick();
	}
}

function tick() {
	cancelAnimationFrame(raf);
	const loop = () => {
		if (mixer && !scrub) position.value = mixer.position;
		draw();
		if (mixer?.playing) raf = requestAnimationFrame(loop);
	};
	raf = requestAnimationFrame(loop);
}

let recalcTimer = 0;
/** applica lo stato all'audio subito e ricalcola la waveform poco dopo */
function apply() {
	if (!loaded.value || !mixer) return;
	mixer.setGains(currentGains(loaded.value));
	clearTimeout(recalcTimer);
	recalcTimer = window.setTimeout(async () => {
		const key = stateKey();
		const b = await bandsFor(key);
		// intanto gli stems accesi possono essere cambiati
		if (b && key === stateKey()) {
			bands.value = b;
			waveStem = onlyStem.value;
			draw();
		}
	}, 120);
}
/**
 * clic = accende/spegne lo stem; solo = resta acceso solo lui (di nuovo
 * solo sullo stesso stem = riaccende tutto). Toccare uno stem passa sempre
 * all'ascolto degli stems.
 */
function toggleRole(r: StemRole, solo = false) {
	const wasOriginal = mode.value === "original";
	mode.value = "stems";
	if (solo) {
		const already = roles.value.every((x) => on[x] === (x === r));
		for (const x of roles.value) on[x] = already ? true : x === r;
	} else if (!wasOriginal) on[r] = !on[r];
	apply();
}
function setMode(m: "stems" | "original") {
	if (m === "original" && !hasOriginal.value) return;
	mode.value = m;
	apply();
}
function seekBy(sec: number) {
	if (!mixer || !loaded.value) return;
	mixer.seek(clampTime(mixer.position + sec));
	position.value = mixer.position;
	draw();
}
const isSolo = (r: StemRole) =>
	mode.value === "stems" &&
	roles.value.length > 1 &&
	roles.value.every((x) => on[x] === (x === r));

/* ---------- disegno ---------- */
/** secondi visibili nella vista che scorre: in pixel al secondo (CSS) */
const PX_PER_SEC = 110;
const waveEl = ref<HTMLElement | null>(null);
const canvas = ref<HTMLCanvasElement | null>(null);
const overview = ref<HTMLCanvasElement | null>(null);

/** colori presi dalle variabili CSS, così seguono il tema chiaro/scuro */
let palette: Record<string, string> | null = null;
function colors() {
	if (palette) return palette;
	const cs = getComputedStyle(waveEl.value || document.documentElement);
	const v = (n: string) => cs.getPropertyValue(n).trim();
	palette = {
		low: v("--wave-low"),
		mid: v("--wave-mid"),
		high: v("--wave-high"),
		played: v("--wave-played"),
		head: v("--wave-head"),
		empty: v("--wave-empty"),
		window: v("--wave-window"),
	};
	return palette;
}
/** bassi, medi e alti: i tre della console, o tre toni del colore dello stem */
function bandColors() {
	const pal = colors();
	if (!waveStem) return [pal.low, pal.mid, pal.high];
	const stem = (pal[waveStem] ??= getComputedStyle(document.documentElement)
		.getPropertyValue(`--stem-${waveStem}`)
		.trim());
	return [
		`color-mix(in srgb, ${stem} 60%, black)`,
		stem,
		`color-mix(in srgb, ${stem} 45%, white)`,
	];
}

function fit(c: HTMLCanvasElement) {
	const dpr = window.devicePixelRatio || 1;
	const w = Math.round(c.clientWidth * dpr);
	const h = Math.round(c.clientHeight * dpr);
	if (c.width !== w || c.height !== h) {
		c.width = w;
		c.height = h;
	}
	const g = c.getContext("2d")!;
	g.clearRect(0, 0, w, h);
	return { g, w, h, dpr };
}

/**
 * Disegna le 3 bande, una sopra l'altra; `at(x)` dice quale tratto di
 * colonne (anche frazionario) cade sotto il pixel x.
 */
function drawBands(
	g: CanvasRenderingContext2D,
	b: Bands,
	w: number,
	h: number,
	at: (x: number) => [number, number]
) {
	const mid = h / 2;
	const len = b.low.length;
	const [low, middle, high] = bandColors();
	const layer = (
		arr: Float32Array,
		ref: number,
		scale: number,
		color: string
	) => {
		const tops = new Float32Array(w);
		for (let x = 0; x < w; x++) {
			const [a, z] = at(x);
			let m = 0;
			if (z > 0 && a < len - 1) {
				if (z - a <= 1) {
					// meno di una colonna per pixel: interpola, così non viene a scalini
					const f = Math.max(0, a);
					const i = Math.floor(f);
					const fr = f - i;
					m = arr[i] * (1 - fr) + (arr[Math.min(len - 1, i + 1)] || 0) * fr;
				} else {
					const end = Math.min(len, Math.ceil(z));
					for (let i = Math.max(0, Math.floor(a)); i < end; i++)
						if (arr[i] > m) m = arr[i];
				}
			}
			tops[x] = Math.min(1, m / ref) * scale * (mid - 1);
		}
		g.fillStyle = color;
		g.beginPath();
		g.moveTo(0, mid);
		for (let x = 0; x < w; x++) g.lineTo(x, mid - tops[x]);
		for (let x = w - 1; x >= 0; x--) g.lineTo(x, mid + tops[x]);
		g.closePath();
		g.fill();
	};
	layer(b.low, refs.low, 1, low);
	layer(b.mid, refs.mid, 0.78, middle);
	layer(b.high, refs.high, 0.5, high);
}

/** vista ingrandita: la testina sta al centro e la waveform scorre */
function drawZoom() {
	const c = canvas.value;
	if (!c) return;
	const { g, w, h, dpr } = fit(c);
	const pal = colors();
	const b = bands.value;
	const cx = Math.round(w / 2);
	const pps = PX_PER_SEC * dpr;
	if (b) {
		// ogni colonna di pixel corrisponde sempre allo stesso tratto di brano
		// (colonna assoluta k): scorrendo la forma resta identica e si sposta
		// soltanto, invece di essere ricampionata a ogni fotogramma (tremolio)
		const first = Math.round(position.value * pps) - cx;
		drawBands(g, b, w, h, (x) => {
			const k = first + x;
			return [(k / pps) * b.rate, ((k + 1) / pps) * b.rate];
		});
	} else {
		g.fillStyle = pal.empty;
		g.fillRect(0, h / 2 - dpr, w, 2 * dpr);
	}
	if (loaded.value?.duration) {
		g.fillStyle = pal.played;
		g.fillRect(0, 0, cx, h);
		g.fillStyle = pal.head;
		g.fillRect(cx - dpr, 0, 2 * dpr, h);
	}
}

/** panoramica del brano intero, con la finestra visibile sopra evidenziata */
function drawOverview() {
	const c = overview.value;
	if (!c) return;
	const { g, w, h, dpr } = fit(c);
	const pal = colors();
	const b = bands.value;
	const dur = loaded.value?.duration || 0;
	if (b) {
		const len = b.low.length;
		drawBands(g, b, w, h, (x) => [(x / w) * len, ((x + 1) / w) * len]);
	} else {
		g.fillStyle = pal.empty;
		g.fillRect(0, h / 2 - dpr, w, 2 * dpr);
	}
	if (dur) {
		const px = (position.value / dur) * w;
		g.fillStyle = pal.played;
		g.fillRect(0, 0, px, h);
		// quanto si vede nella vista ingrandita
		const zw = canvas.value?.clientWidth || 0;
		const span = (zw / PX_PER_SEC / dur) * w;
		g.fillStyle = pal.window;
		g.fillRect(px - span / 2, 0, span, h);
		g.fillStyle = pal.head;
		g.fillRect(Math.round(px) - dpr, 0, 2 * dpr, h);
	}
}

function draw() {
	drawZoom();
	drawOverview();
}

function clampTime(t: number) {
	return Math.min(loaded.value?.duration || 0, Math.max(0, t));
}

/* panoramica: clic o trascinamento = salto in quel punto */
let seeking = false;
function seekAt(e: PointerEvent) {
	const c = overview.value;
	if (!c || !mixer || !loaded.value) return;
	const r = c.getBoundingClientRect();
	const x = Math.min(1, Math.max(0, (e.clientX - r.left) / r.width));
	mixer.seek(x * loaded.value.duration);
	position.value = mixer.position;
	draw();
}
function onOverDown(e: PointerEvent) {
	seeking = true;
	(e.target as HTMLElement).setPointerCapture(e.pointerId);
	seekAt(e);
}
function onOverMove(e: PointerEvent) {
	if (seeking) seekAt(e);
}
function onOverUp() {
	seeking = false;
}

/* vista ingrandita: trascinando si sposta la waveform sotto la testina,
   come sulle console; l'audio salta al punto quando si rilascia */
let scrub: { x: number; pos: number } | null = null;
const scrubbing = ref(false);
function onZoomDown(e: PointerEvent) {
	if (!loaded.value) return;
	scrub = { x: e.clientX, pos: position.value };
	scrubbing.value = true;
	(e.target as HTMLElement).setPointerCapture(e.pointerId);
}
function onZoomMove(e: PointerEvent) {
	if (!scrub) return;
	position.value = clampTime(scrub.pos - (e.clientX - scrub.x) / PX_PER_SEC);
	draw();
}
function onZoomUp() {
	if (!scrub) return;
	scrub = null;
	scrubbing.value = false;
	if (mixer) {
		mixer.seek(position.value);
		position.value = mixer.position;
	}
	draw();
}

function onKey(e: KeyboardEvent) {
	const tag = (e.target as HTMLElement)?.tagName;
	if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT") return;
	if (e.ctrlKey || e.metaKey || e.altKey) return;
	if (e.code === "Space") {
		e.preventDefault();
		togglePlay();
	} else if (e.code === "ArrowLeft" || e.code === "ArrowRight") {
		e.preventDefault();
		seekBy((e.code === "ArrowLeft" ? -1 : 1) * (e.shiftKey ? 15 : 5));
	} else if (e.code === "KeyA") {
		setMode(mode.value === "original" ? "stems" : "original");
	} else if (/^Digit[1-9]$/.test(e.code)) {
		const r = roles.value[Number(e.code.slice(5)) - 1];
		if (r) toggleRole(r, e.shiftKey);
	}
}

let ro: ResizeObserver | null = null;
let themeObs: MutationObserver | null = null;
onMounted(() => {
	load();
	window.addEventListener("keydown", onKey);
	ro = new ResizeObserver(() => draw());
	if (canvas.value) ro.observe(canvas.value);
	if (overview.value) ro.observe(overview.value);
	// cambio di tema: rilegge i colori e ridisegna
	themeObs = new MutationObserver(() => {
		palette = null;
		draw();
	});
	themeObs.observe(document.documentElement, {
		attributes: true,
		attributeFilter: ["data-theme", "style"],
	});
});
watch(
	() => props.track.id,
	() => load()
);
// se parte il player della libreria, il pre-ascolto si ferma
watch(
	() => player.playing,
	(p) => {
		if (p && mixer?.playing) {
			mixer.pause();
			playing.value = false;
		}
	}
);

function cleanup() {
	abort?.abort();
	cancelAnimationFrame(raf);
	clearTimeout(recalcTimer);
	mixer?.destroy();
	mixer = null;
	loaded.value = null;
	playing.value = false;
}
onBeforeUnmount(() => {
	cleanup();
	window.removeEventListener("keydown", onKey);
	ro?.disconnect();
	themeObs?.disconnect();
});
</script>

<template>
	<section class="stem-preview" :aria-label="t('stemsPage.preview.title')">
		<div class="stem-preview__head">
			<img v-if="cover" :src="cover" alt="" class="stem-preview__cover" />
			<span v-else class="stem-preview__cover library__cover-placeholder"
				><i class="material-icons">music_note</i></span
			>
			<button
				class="stem-preview__play"
				:disabled="state !== 'ready'"
				:title="
					playing ? t('stemsPage.preview.pause') : t('stemsPage.preview.play')
				"
				@click="togglePlay"
			>
				<i class="material-icons">{{ playing ? "pause" : "play_arrow" }}</i>
			</button>
			<div class="stem-preview__info">
				<p class="stem-preview__title">{{ track.title }}</p>
				<p class="stem-preview__artist">{{ track.artist }}</p>
			</div>

			<div class="stem-preview__toggles">
				<template v-if="state === 'ready' && roles.length">
					<!-- A/B: file originale contro stems ricombinati -->
					<div
						v-if="hasOriginal"
						class="stem-ab"
						role="group"
						:aria-label="t('stemsPage.preview.abLabel')"
					>
						<button
							class="stem-ab__btn"
							:class="{ 'is-on': mode === 'original' }"
							:aria-pressed="mode === 'original'"
							:title="t('stemsPage.preview.originalHint')"
							@click="setMode('original')"
						>
							{{ t("stemsPage.preview.originalShort") }}
						</button>
						<button
							class="stem-ab__btn"
							:class="{ 'is-on': mode === 'stems' }"
							:aria-pressed="mode === 'stems'"
							:title="t('stemsPage.preview.stemsHint')"
							@click="setMode('stems')"
						>
							{{ t("stemsPage.preview.stemsShort") }}
						</button>
					</div>
					<div
						class="stem-preview__pads"
						:class="{ 'is-bypassed': mode === 'original' }"
					>
						<button
							v-for="(r, i) in roles"
							:key="r"
							class="stem-toggle"
							:class="{ 'is-on': on[r], 'is-solo': isSolo(r) }"
							:style="{ '--stem': `var(--stem-${r})` }"
							:aria-pressed="on[r]"
							:title="
								t(`stemsPage.short.${r}`) +
								' — ' +
								t('stemsPage.preview.padHint', { key: i + 1 })
							"
							@click="toggleRole(r, $event.shiftKey)"
							@contextmenu.prevent="toggleRole(r, true)"
						>
							<StemIcon :role="r" class="stem-toggle__icon" />
							<span>{{ t(`stemsPage.short.${r}`) }}</span>
							<span v-if="isSolo(r)" class="stem-toggle__solo">S</span>
						</button>
					</div>
				</template>
				<span v-else-if="state === 'ready'" class="stem-preview__hint">{{
					t("stemsPage.preview.noStems")
				}}</span>
			</div>

			<button
				class="stem-preview__close"
				:title="t('stemsPage.preview.close')"
				@click="emit('close')"
			>
				<i class="material-icons">close</i>
			</button>
		</div>

		<div class="stem-preview__wave-row">
			<span class="stem-preview__time">{{ fmt(position) }}</span>
			<div class="stem-preview__waves">
				<div ref="waveEl" class="stem-preview__wave">
					<canvas
						ref="canvas"
						class="stem-preview__canvas"
						:class="{ 'is-scrubbing': scrubbing }"
						@pointerdown="onZoomDown"
						@pointermove="onZoomMove"
						@pointerup="onZoomUp"
						@pointercancel="onZoomUp"
					></canvas>
					<div
						v-if="state === 'loading' || (state === 'ready' && !bands)"
						class="stem-preview__status"
					>
						<span class="stem-preview__spinner"></span>
						{{ t("stemsPage.preview.loading") }}
					</div>
					<div v-else-if="state === 'error'" class="stem-preview__status">
						{{ t("stemsPage.preview.failed") }}
					</div>
				</div>
				<canvas
					ref="overview"
					class="stem-preview__overview"
					@pointerdown="onOverDown"
					@pointermove="onOverMove"
					@pointerup="onOverUp"
				></canvas>
			</div>
			<span class="stem-preview__time">{{ fmt(loaded?.duration || 0) }}</span>
		</div>
		<p v-if="state === 'ready'" class="stem-preview__keys">
			<span
				><kbd>{{ t("stemsPage.preview.keySpace") }}</kbd>
				{{ t("stemsPage.preview.keyPlay") }}</span
			>
			<span v-if="roles.length"
				><kbd>1</kbd>–<kbd>{{ roles.length }}</kbd>
				{{ t("stemsPage.preview.keyStems") }}</span
			>
			<span v-if="roles.length > 1"
				><kbd>⇧</kbd>+{{ t("stemsPage.preview.keyClick") }}
				{{ t("stemsPage.preview.keySolo") }}</span
			>
			<span v-if="hasOriginal"
				><kbd>A</kbd> {{ t("stemsPage.preview.keyAb") }}</span
			>
			<span><kbd>←</kbd><kbd>→</kbd> {{ t("stemsPage.preview.keySeek") }}</span>
		</p>
	</section>
</template>

<style scoped>
/* sezione della pagina (non un riquadro sopra la lista): resta in cima
   mentre si scorre la libreria degli stems per cambiare brano */
.stem-preview {
	position: sticky;
	top: 0;
	z-index: 20;
	margin: 0 -10px 16px;
	padding: 16px 10px;
	border-bottom: 1px solid var(--border-subtle);
	background: var(--main-background);
	/* colori della waveform (console: bassi blu, medi arancio, alti bianchi) */
	--wave-bg: #000;
	--wave-low: #1f5fe0;
	--wave-mid: #f39c12;
	--wave-high: #ffffff;
	--wave-played: rgba(0, 0, 0, 0.45);
	--wave-head: #fff;
	--wave-empty: rgba(255, 255, 255, 0.08);
	--wave-window: rgba(255, 255, 255, 0.12);
}
.stem-preview__head {
	display: flex;
	align-items: center;
	gap: 12px;
	margin-bottom: 10px;
}
.stem-preview__cover {
	width: 48px;
	height: 48px;
	border-radius: 4px;
	object-fit: cover;
	flex-shrink: 0;
}
.stem-preview__play {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 40px;
	height: 40px;
	flex-shrink: 0;
	border: 0;
	border-radius: 9999px;
	background: var(--primary-color);
	color: var(--primary-text, #000);
	cursor: pointer;
	transition: transform 100ms ease;
}
.stem-preview__play:hover:not(:disabled) {
	transform: scale(1.06);
}
.stem-preview__play:disabled {
	opacity: 0.4;
	cursor: default;
}
.stem-preview__play .material-icons {
	font-size: 26px;
}
.stem-preview__info {
	min-width: 0;
	flex: 1 1 auto;
}
.stem-preview__title {
	margin: 0;
	overflow: hidden;
	color: var(--foreground);
	font-size: 0.9375rem;
	font-weight: 700;
	white-space: nowrap;
	text-overflow: ellipsis;
}
.stem-preview__artist {
	margin: 0;
	overflow: hidden;
	color: var(--muted-foreground);
	font-size: 0.8125rem;
	white-space: nowrap;
	text-overflow: ellipsis;
}
.stem-preview__toggles {
	display: flex;
	align-items: center;
	gap: 12px;
	flex-shrink: 0;
}
.stem-toggle {
	display: inline-flex;
	align-items: center;
	gap: 6px;
	height: 32px;
	padding: 0 12px 0 8px;
	border: 1px solid color-mix(in srgb, currentColor 40%, transparent);
	border-radius: 9999px;
	background: transparent;
	color: var(--muted-foreground);
	font-size: 0.8125rem;
	font-weight: 700;
	cursor: pointer;
	transition:
		background 120ms ease,
		color 120ms ease,
		border-color 120ms ease;
}
.stem-toggle:hover:not(:disabled) {
	border-color: currentColor;
	color: var(--foreground);
}
/* acceso: nel colore dello stem */
.stem-toggle.is-on {
	border-color: var(--stem);
	background: var(--stem);
	color: #fff;
}
.stem-toggle .stem-toggle__icon {
	width: 20px;
	height: 20px;
	-webkit-mask-size: 200%;
	mask-size: 200%;
}
.stem-toggle:not(.is-on) .stem-toggle__icon {
	opacity: 0.6;
}
.stem-preview__pads {
	display: flex;
	align-items: center;
	gap: 8px;
	transition: opacity 150ms ease;
}
/* ascolto dell'originale: gli stem restano visibili ma "scavalcati" */
.stem-preview__pads.is-bypassed {
	opacity: 0.4;
}
.stem-toggle.is-solo {
	box-shadow:
		0 0 0 2px var(--main-background),
		0 0 0 3px var(--stem);
}
.stem-toggle__solo {
	display: inline-grid;
	place-items: center;
	width: 16px;
	height: 16px;
	margin-right: -4px;
	border-radius: 3px;
	background: rgba(0, 0, 0, 0.25);
	font-size: 10px;
}
/* A/B: interruttore a due posizioni */
.stem-ab {
	display: inline-flex;
	padding: 2px;
	border-radius: 9999px;
	background: var(--secondary-background);
}
.stem-ab__btn {
	height: 28px;
	padding: 0 12px;
	border: 0;
	border-radius: 9999px;
	background: transparent;
	color: var(--muted-foreground);
	font-size: 0.8125rem;
	font-weight: 700;
	cursor: pointer;
	transition:
		background 120ms ease,
		color 120ms ease;
}
.stem-ab__btn:hover:not(.is-on) {
	color: var(--foreground);
}
.stem-ab__btn.is-on {
	background: var(--foreground);
	color: var(--main-background);
}
.stem-preview__keys {
	display: flex;
	flex-wrap: wrap;
	gap: 4px 16px;
	margin: 8px 0 0 46px;
	color: var(--muted-foreground);
	font-size: 0.75rem;
}
.stem-preview__keys kbd {
	display: inline-grid;
	place-items: center;
	min-width: 18px;
	height: 18px;
	margin-right: 2px;
	padding: 0 4px;
	border: 1px solid var(--border-subtle, rgba(255, 255, 255, 0.15));
	border-radius: 4px;
	font-family: inherit;
	font-size: 0.6875rem;
	font-weight: 700;
	color: var(--foreground);
}
.stem-preview__hint {
	color: var(--muted-foreground);
	font-size: 0.8125rem;
}
.stem-preview__close {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 32px;
	height: 32px;
	flex-shrink: 0;
	border: 0;
	border-radius: 9999px;
	background: transparent;
	color: var(--muted-foreground);
	cursor: pointer;
}
.stem-preview__close:hover {
	background: var(--row-hover);
	color: var(--foreground);
}
.stem-preview__wave-row {
	display: flex;
	align-items: flex-start;
	gap: 10px;
}
/* i tempi stanno a metà della forma d'onda grande, non dell'intero blocco */
.stem-preview__time {
	display: flex;
	align-items: center;
	justify-content: center;
	height: 96px;
	width: 36px;
	flex-shrink: 0;
	color: var(--muted-foreground);
	font-size: 0.75rem;
	font-variant-numeric: tabular-nums;
	text-align: center;
}
.stem-preview__waves {
	display: flex;
	flex: 1 1 auto;
	flex-direction: column;
	gap: 6px;
	min-width: 0;
}
.stem-preview__wave {
	position: relative;
	height: 96px;
	border-radius: 4px;
	background: var(--wave-bg);
	overflow: hidden;
}
.stem-preview__canvas {
	display: block;
	width: 100%;
	height: 100%;
	cursor: grab;
	touch-action: none;
}
.stem-preview__canvas.is-scrubbing {
	cursor: grabbing;
}
.stem-preview__overview {
	display: block;
	width: 100%;
	height: 28px;
	border-radius: 4px;
	background: var(--wave-bg);
	cursor: pointer;
	touch-action: none;
}
.stem-preview__status {
	position: absolute;
	inset: 0;
	display: flex;
	align-items: center;
	justify-content: center;
	gap: 8px;
	color: var(--muted-foreground);
	font-size: 0.8125rem;
	pointer-events: none;
}
.stem-preview__spinner {
	width: 14px;
	height: 14px;
	border: 2px solid color-mix(in srgb, var(--foreground) 20%, transparent);
	border-top-color: var(--primary-color);
	border-radius: 50%;
	animation: stem-spin 0.8s linear infinite;
}
@keyframes stem-spin {
	to {
		transform: rotate(360deg);
	}
}
@media (prefers-reduced-motion: reduce) {
	.stem-preview__spinner {
		animation: none;
	}
}
</style>

<style>
/* tema chiaro: sfondo chiaro, colori delle bande come nel tema scuro */
:root[data-theme="light"] .stem-preview {
	--wave-bg: #f2f2f2;
	--wave-low: #2f6fea;
	--wave-mid: #f29111;
	--wave-high: #ffffff;
	--wave-played: rgba(255, 255, 255, 0.5);
	--wave-head: #121212;
	--wave-empty: rgba(0, 0, 0, 0.1);
	--wave-window: rgba(0, 0, 0, 0.07);
}
</style>
