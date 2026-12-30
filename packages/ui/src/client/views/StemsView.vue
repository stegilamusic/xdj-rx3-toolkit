<script setup lang="ts">
import {
	dragMissingStems,
	loadMissingStems,
	missingStems,
	openMissingStems,
} from "@/utils/missing-stems";
import {
	computed,
	onBeforeUnmount,
	onMounted,
	reactive,
	ref,
	watch,
} from "vue";
import { useI18n } from "vue-i18n";
import {
	formatSize,
	isNew,
	readStorage,
	splitArtists,
	writeStorage,
} from "@/utils/library-common";
import BaseTab from "@/components/globals/BaseTab.vue";
import BaseTabs from "@/components/globals/BaseTabs.vue";
import { confirmDialog } from "@/utils/confirm";
import { emitter } from "@/utils/emitter";
import { toast } from "@/utils/toasts";
import { errorText } from "@/utils/error-text";
import { loadLibraryFolder } from "@/utils/library-background";
import StemEngine from "@/components/stems/StemEngine.vue";
import StemDrive from "@/components/stems/StemDrive.vue";
import StemPreview from "@/components/stems/StemPreview.vue";
import { libraryNav } from "@/utils/library-nav";
import UnreachableNotice from "@/components/globals/UnreachableNotice.vue";
import { stemsFoldersReady, stemsReach } from "@/utils/stems-reach";
import {
	notifyStemChanged,
	separatingKey,
	separatingRoles,
	stemRefreshTick,
} from "@/utils/stem-refresh";
import { useStemEngine } from "@/use/stem-engine";

const { t } = useI18n();
const { stemEngine, loadStemEngine } = useStemEngine();

/**
 * Pagina "Stems": gestione della separazione vocal/drums dei brani della
 * libreria tramite l'account LALAL.AI Pro dell'utente, oppure con il motore su
 * questo computer (vedi @/use/stem-engine). Vocal (e drums, se
 * separato) vengono preparati in background (anche all'apertura dell'app)
 * in un pacchetto .rx3stem pronto dentro l'app stessa: esportarlo sulla
 * chiavetta USB della console e' quindi una semplice copia. Il basso non e'
 * supportato come stem separato dalla console, quindi non e' tra i ruoli
 * proposti qui.
 *
 * L'instrumental non e' mai un file separato: basta avere il vocal per
 * averla anche "disponibile", perche' e' la console stessa a ricavarla dal
 * vocal (lo stesso principio del toggle vocal/instrumental sui pad della
 * mesa) - vedi lalalSeparateTrack/getStemPresence in packages/library.
 *
 * Il vocal dei brani FLAC viene anche estratto automaticamente in
 * background ad ogni scansione della libreria (vedi autoExtractVocalsForFlac
 * in packages/app/src/main.ts): qui c'e' solo l'estrazione manuale/completa
 * (vocal+drums) su richiesta.
 */

interface Track {
	id: number;
	path: string;
	title: string;
	artist: string;
	codec?: string;
	bitrate?: number;
	lossless?: number;
	cover_id?: string;
	added_at?: number;
}

const STEM_ROLES = ["vocals", "instrumental", "drums"] as const;
/** targhette brevi, i nomi usati dalle console (rekordbox) */
const STEM_TAG: Record<(typeof STEM_ROLES)[number], string> = {
	vocals: "VOCAL",
	instrumental: "INST",
	drums: "DRUMS",
};

/** brano aperto nel pre-ascolto (waveform + interruttori degli stems) */
const previewTrack = ref<Track | null>(null);
function openPreview(track: Track) {
	previewTrack.value = track;
}

const SECTIONS = ["all", "vocals", "drums", "none"] as const;
type Section = (typeof SECTIONS)[number];
const section = ref<Section>("all");

const VIEW_KEY = "rx3-stems-view";
const view = ref<"grid" | "list">(
	readStorage(VIEW_KEY) === "list" ? "list" : "grid"
);
watch(view, (v) => writeStorage(VIEW_KEY, v));

// dimensioni fisse, uguali alla Libreria
const zoomStyle = {
	"--lib-card": "180px",
	"--lib-row": "56px",
	"--lib-thumb": "40px",
};

const tracks = ref<Track[]>([]);
const presence = reactive<Record<number, Record<string, boolean>>>({});
/** la stessa casella in alto filtra Libreria e Stems */
const query = computed(() => libraryNav.search);
const scanActivity = reactive<{
	active: boolean;
	current: number;
	total: number;
	trackKey: string;
}>({ active: false, current: 0, total: 0, trackKey: "" });
const scanActivityPercent = computed(() =>
	scanActivity.total > 0
		? Math.round((scanActivity.current / scanActivity.total) * 100)
		: 0
);
let scanActivityHideTimer: ReturnType<typeof setTimeout> | null = null;
let scanStartTime = 0;
const scanEta = ref("");
const brokenCovers = reactive<Record<string, boolean>>({});
const folderStats = ref<{ files: number; bytes: number }>({
	files: 0,
	bytes: 0,
});

function tracksLabel(n: number): string {
	return n === 1
		? t("library.oneTrack")
		: t("library.tracksCount", { count: n });
}

function hasStem(track: Track, role: string) {
	return !!presence[track.id]?.[role];
}
function hasAnyStem(track: Track) {
	return STEM_ROLES.some((role) => hasStem(track, role));
}

// Click sull'icona grigia di uno stem non ancora presente: lo separa al
// volo. Con LALAL.AI prima c'e' un avviso con i minuti rimanenti sull'account
// (li consuma); su questo computer il brano va in coda subito. "instrumental" non e' mai un file separato: cliccandola si
// separa il vocal (stems:createRole lo sa gia' fare da solo).
function isSeparatingRole(track: Track, role: string): boolean {
	return !!separatingRoles[separatingKey(track.id, role)];
}

async function confirmLalal(track: Track, role: string): Promise<boolean> {
	let confirmMsg: string;
	try {
		const limits = await window.api?.invoke("stems:getLalalLimits");
		confirmMsg = t("stemsPage.createRoleConfirm", {
			minutes: limits?.processDurationLeft ?? "?",
			role: t(`stemsPage.roles.${role}`),
			track: [track.artist, track.title].filter(Boolean).join(" - "),
		});
	} catch (e) {
		toast(errorText(e, t("stemsPage.stemsFailed")), "error");
		return false;
	}
	// Finestra di conferma nello stile dell'app (vedi @/utils/confirm.ts),
	// non il confirm() nativo del sistema operativo.
	return confirmDialog(confirmMsg);
}

async function onRoleIconClick(track: Track, role: string) {
	if (hasStem(track, role) || isSeparatingRole(track, role)) return;
	// il risultato non si potrebbe salvare: niente minuti LALAL.AI consumati
	if (!stemsFoldersReady()) return;
	const onThisComputer = stemEngine.name === "local";
	if (onThisComputer) {
		if (stemEngine.local?.state !== "ready") {
			toast(t("stemsPage.local.notReady"), "error");
			return;
		}
	} else if (!(await confirmLalal(track, role))) return;

	const key = separatingKey(track.id, role);
	separatingRoles[key] = true;
	try {
		const result = await window.api?.invoke(
			"stems:createRole",
			track.id,
			track.path,
			role
		);
		await refreshPresence();
		// avvisa anche la pagina aperta nel frattempo: questa può essere chiusa
		notifyStemChanged();
		// i minuti LALAL.AI cambiano dopo ogni separazione
		if (!onThisComputer) loadLalalLimits();
		// L'audio e' comunque stato separato: solo la preparazione del file
		// per la console (passo locale) puo' essere fallita - segnalato a
		// parte, senza farlo passare inosservato.
		if (result?.rx3StemError)
			toast(
				t("stemsPage.rx3PrepareFailed", { error: result.rx3StemError }),
				"error"
			);
	} catch (e) {
		toast(errorText(e, t("stemsPage.stemsFailed")), "error");
	} finally {
		delete separatingRoles[key];
	}
}

const filtered = computed(() => {
	const q = query.value.trim().toLowerCase();
	if (!q) return tracks.value;
	return tracks.value.filter(
		(tr) =>
			tr.title?.toLowerCase().includes(q) ||
			tr.artist?.toLowerCase().includes(q)
	);
});

const sectioned = computed(() => {
	switch (section.value) {
		case "vocals":
			return filtered.value.filter((tr) => hasStem(tr, "vocals"));
		case "drums":
			return filtered.value.filter((tr) => hasStem(tr, "drums"));
		case "none":
			return filtered.value.filter((tr) => !hasAnyStem(tr));
		default:
			return filtered.value;
	}
});

function coverUrl(track: Track): string | null {
	if (!track.cover_id || brokenCovers[track.cover_id]) return null;
	return `rx3-cover://covers/${track.cover_id}`;
}
function onCoverErr(track: Track) {
	if (track.cover_id) brokenCovers[track.cover_id] = true;
}

async function loadTracks() {
	// solo la cartella in uso: il database ricorda anche quelle di prima
	const folder = await loadLibraryFolder();
	const result =
		folder && (await window.api?.invoke("library:getTracks", folder));
	tracks.value = result || [];
	await refreshPresence();
}

async function refreshPresence() {
	const ids = tracks.value.map((tr) => tr.id);
	if (!ids.length) return;
	const result = await window.api?.invoke("stems:getPresence", ids);
	if (result) Object.assign(presence, result);
}

async function loadFolderStats() {
	const result = await window.api?.invoke("stems:getFolderStats");
	if (result) folderStats.value = result;
}

async function openMissing(role: "vocals" | "drums") {
	try {
		await openMissingStems(role);
	} catch (e) {
		toast(errorText(e, t("stemsPage.stemsFailed")), "error");
	}
}

interface LalalLimits {
	email: string;
	option: string;
	processDurationLimit: number;
	processDurationUsed: number;
	processDurationLeft: number;
	renewDate?: string;
}
const lalalLimits = ref<LalalLimits | null>(null);
const lalalLimitsError = ref("");
/** manca la API key LALAL.AI: invece dell'errore mostriamo come collegarla */
const lalalNeedsKey = ref(false);

async function loadLalalLimits() {
	try {
		lalalLimits.value = await window.api?.invoke("stems:getLalalLimits");
		lalalLimitsError.value = "";
		lalalNeedsKey.value = false;
	} catch (e) {
		const msg = errorText(e, t("stemsPage.stemsFailed"));
		lalalNeedsKey.value = /api key/i.test(msg);
		lalalLimitsError.value = lalalNeedsKey.value ? "" : msg;
	}
}

const minutesFmt = (n: number) =>
	n.toLocaleString(undefined, { maximumFractionDigits: 1 });
const usedPercent = computed(() => {
	const l = lalalLimits.value;
	if (!l?.processDurationLimit) return 0;
	return Math.min(100, (l.processDurationUsed / l.processDurationLimit) * 100);
});

// Nessuna scansione automatica: l'utente sceglie manualmente di quali brani
// fare gli stem cliccando sulle icone vocali/drums accanto a ogni traccia.

function formatEta(seconds: number): string {
	if (seconds <= 0) return "";
	const m = Math.ceil(seconds / 60);
	if (m < 1) return t("stemsPage.etaSeconds", { s: Math.ceil(seconds) });
	return t("stemsPage.etaMinutes", { m });
}

function onScanProgress(payload: {
	current: number;
	total: number;
	trackKey: string;
}) {
	if (!payload) return;
	if (scanActivityHideTimer) {
		clearTimeout(scanActivityHideTimer);
		scanActivityHideTimer = null;
	}
	if (!scanActivity.active) {
		// primo aggiornamento: salva l'orario di inizio
		scanStartTime = Date.now();
		scanEta.value = "";
	}
	scanActivity.active = true;
	scanActivity.current = payload.current;
	scanActivity.total = payload.total;
	scanActivity.trackKey = payload.trackKey;

	// stima tempo rimanente
	if (payload.current > 0 && payload.total > payload.current) {
		const elapsed = (Date.now() - scanStartTime) / 1000;
		const secPerItem = elapsed / payload.current;
		const remaining = (payload.total - payload.current) * secPerItem;
		scanEta.value = formatEta(remaining);
	} else {
		scanEta.value = "";
	}

	if (payload.total > 0 && payload.current >= payload.total) {
		// scansione finita: lascia il 100% visibile un momento, poi nascondi
		scanEta.value = "";
		scanActivityHideTimer = setTimeout(() => {
			scanActivity.active = false;
		}, 1200);
	}
}

onMounted(() => {
	// come la Libreria: espande il contenitore quasi a tutta larghezza
	document.getElementById("container")?.classList.add("container--wide");
	loadTracks();
	loadFolderStats();
	loadMissingStems();
	loadStemEngine();
	window.api?.receive("stems:scanProgress", onScanProgress);
	// niente scansione automatica: l'utente sceglie manualmente di quali
	// brani fare gli stem cliccando sulle icone vocali/drums
	// brani aggiunti/rimossi dalla cartella: l'elenco si aggiorna da solo
	emitter.on("library:changed", onLibraryChanged);
});
// i minuti si chiedono a LALAL.AI solo se si separa con lui, e una volta sola:
// dopo una separazione li rilegge onRoleIconClick
watch(
	() => stemEngine.name,
	(name) => {
		if (name === "lalal" && !lalalLimits.value) loadLalalLimits();
	},
	{ immediate: true }
);
// cartelle degli stems di nuovo raggiungibili, o stem creato altrove
watch(stemRefreshTick, () => {
	refreshPresence();
	loadFolderStats();
});
function onLibraryChanged() {
	loadTracks();
	loadFolderStats();
}

onBeforeUnmount(() => {
	document.getElementById("container")?.classList.remove("container--wide");
	emitter.off("library:changed", onLibraryChanged);
});
</script>

<template>
	<div class="library stems-page" :style="zoomStyle">
		<h1 class="page-title page-title--tight">{{ t("stemsPage.title") }}</h1>
		<p class="stems-page__intro">{{ t("stemsPage.intro") }}</p>

		<!-- Cartella Stems o rx3stems non raggiungibile (es. disco di rete spento) -->
		<UnreachableNotice
			v-if="stemsReach.unreachable.length"
			:title="t('stemsPage.unreachable.title')"
			:text="
				t('stemsPage.unreachable.desc', {
					folder: stemsReach.unreachable.join(', '),
				})
			"
		/>

		<StemEngine>
			<!-- Riepilogo account LALAL.AI: minuti rimanenti e data rinnovo -->
			<div v-if="lalalLimits" class="stems-page__account-banner">
				<div class="stems-page__account-row">
					<span class="stems-page__account-minutes">
						<strong>{{ minutesFmt(lalalLimits.processDurationLeft) }}</strong>
						{{ t("stemsPage.minutesLeft") }}
					</span>
					<span v-if="lalalLimits.option" class="stems-page__account-plan">
						{{ lalalLimits.option }}
					</span>
				</div>
				<div
					v-if="lalalLimits.processDurationLimit"
					class="stems-page__account-meter"
					:title="
						t('stemsPage.minutesUsed', {
							used: minutesFmt(lalalLimits.processDurationUsed),
							total: minutesFmt(lalalLimits.processDurationLimit),
						})
					"
				>
					<div
						class="stems-page__account-meter-fill"
						:style="{ width: usedPercent + '%' }"
					></div>
				</div>
				<div class="stems-page__account-row stems-page__account-sub">
					<span v-if="lalalLimits.processDurationLimit">{{
						t("stemsPage.minutesUsed", {
							used: minutesFmt(lalalLimits.processDurationUsed),
							total: minutesFmt(lalalLimits.processDurationLimit),
						})
					}}</span>
				</div>
			</div>
			<div v-else-if="lalalNeedsKey" class="stems-page__connect">
				<i class="material-icons stems-page__connect-icon">graphic_eq</i>
				<div class="min-w-0">
					<p class="stems-page__connect-title">
						{{ t("stemsPage.connectTitle") }}
					</p>
					<p class="stems-page__connect-text">
						{{ t("stemsPage.connectText") }}
					</p>
				</div>
				<router-link :to="{ name: 'Settings' }" class="stems-page__connect-btn">
					{{ t("stemsPage.connectAction") }}
				</router-link>
			</div>
			<p v-else-if="lalalLimitsError" class="stems-page__account-error">
				{{ lalalLimitsError }}
			</p>
		</StemEngine>

		<p class="secondary-text mb-4 flex flex-wrap items-center gap-x-2">
			<span class="font-bold">{{
				t("stemsPage.folderStats", {
					files: folderStats.files,
					size: formatSize(folderStats.bytes),
				})
			}}</span>
		</p>

		<!-- brani senza stems, da trascinare nell'app LALAL.AI -->
		<p v-if="missingStems.counts" class="secondary-text stems-page__missing">
			<span>{{ t("stemsPage.missing.label") }}</span>
			<button
				v-for="role in ['vocals', 'drums'] as const"
				:key="role"
				class="stems-page__missing-item"
				:draggable="!!missingStems.counts[role]"
				:disabled="!missingStems.counts[role]"
				:title="t('stemsPage.missing.hint')"
				@dragstart.prevent="dragMissingStems(role)"
				@click="openMissing(role)"
			>
				<i class="material-icons" aria-hidden="true">drag_indicator</i>
				{{
					t(`stemsPage.missing.${role}`, {
						count: missingStems.counts[role] ?? "…",
					})
				}}
			</button>
			<span>{{ t("stemsPage.missing.drag") }}</span>
		</p>

		<StemDrive />

		<div v-if="scanActivity.active" class="stems-page__scan-activity">
			<p class="stems-page__scan-activity-label">
				{{
					t("stemsPage.scanProgressLabel", {
						current: scanActivity.current,
						total: scanActivity.total,
						track: scanActivity.trackKey,
					})
				}}
				<strong>{{ scanActivityPercent }}%</strong>
				<span v-if="scanEta" class="stems-page__eta">· {{ scanEta }}</span>
			</p>
			<div class="stems-page__progress-bar">
				<div
					class="stems-page__progress-bar-fill"
					:style="{ width: scanActivityPercent + '%' }"
				/>
			</div>
		</div>

		<BaseTabs>
			<BaseTab
				v-for="s in SECTIONS"
				:key="s"
				:class="{ active: section === s }"
				@click="section = s"
			>
				{{ t(`stemsPage.tabs.${s}`) }}
			</BaseTab>
		</BaseTabs>

		<!-- pre-ascolto: sezione della pagina, resta in vista mentre scegli un altro brano -->
		<StemPreview
			v-if="previewTrack"
			:track="previewTrack"
			:cover="coverUrl(previewTrack)"
			@close="previewTrack = null"
		/>

		<p class="secondary-text mb-4 flex flex-wrap items-center gap-x-2">
			<span>{{ tracksLabel(sectioned.length) }}</span>
			<span class="library__view-toggle" role="group">
				<button
					:class="{ 'is-active': view === 'grid' }"
					:title="t('library.viewGrid')"
					:aria-pressed="view === 'grid'"
					@click="view = 'grid'"
				>
					<i class="material-icons">view_module</i>
				</button>
				<button
					:class="{ 'is-active': view === 'list' }"
					:title="t('library.viewList')"
					:aria-pressed="view === 'list'"
					@click="view = 'list'"
				>
					<i class="material-icons">view_list</i>
				</button>
			</span>
		</p>

		<p v-if="!sectioned.length" class="mt-10 text-center text-xl opacity-75">
			{{ t("library.noResults") }}
		</p>

		<div v-else-if="view === 'grid'" class="release-grid library__grid">
			<div
				v-for="track in sectioned"
				:key="track.path"
				class="release library__card"
			>
				<div class="library__cover">
					<img
						v-if="coverUrl(track)"
						:src="coverUrl(track)!"
						:alt="track.title"
						loading="lazy"
						decoding="async"
						@error="onCoverErr(track)"
					/>
					<div v-else class="library__cover-placeholder">
						<i class="material-icons">music_note</i>
					</div>
					<button
						class="library__play"
						:class="{ 'is-current': previewTrack?.id === track.id }"
						:title="t('stemsPage.preview.title')"
						@click.stop="openPreview(track)"
					>
						<i class="material-icons">graphic_eq</i>
					</button>
				</div>

				<div class="library__card-badges">
					<span
						class="library__badge"
						:class="{ 'library__badge--lossless': !!track.lossless }"
					>
						{{ track.codec
						}}<template v-if="track.bitrate && !track.lossless">
							· {{ track.bitrate }}</template
						>
					</span>
					<span v-if="isNew(track)" class="library__new">NEW</span>
				</div>

				<!-- stems: targhette come STEMS in Libreria; piene se lo stem esiste, clic per separarlo -->
				<div class="stem-tags">
					<button
						v-for="role in STEM_ROLES"
						:key="role"
						class="stem-tag"
						:style="{ '--stem': `var(--stem-${role})` }"
						:class="{
							'is-ready': hasStem(track, role),
							'is-busy': isSeparatingRole(track, role),
						}"
						:disabled="hasStem(track, role) || isSeparatingRole(track, role)"
						:title="
							hasStem(track, role)
								? t(`stemsPage.roles.${role}`)
								: t('stemsPage.separate') + ': ' + t(`stemsPage.roles.${role}`)
						"
						@click.stop="onRoleIconClick(track, role)"
					>
						{{ STEM_TAG[role] }}
					</button>
				</div>

				<p class="primary-text truncate font-bold" :title="track.title">
					{{ track.title }}
				</p>
				<p class="secondary-text truncate" :title="track.artist">
					{{ splitArtists(track.artist).join(", ") }}
				</p>
			</div>
		</div>

		<div v-else class="library__table-wrap">
			<table class="sp-tracks table">
				<colgroup>
					<col class="sp-w-num" />
					<col />
					<col class="stems-page__w-stems" />
				</colgroup>
				<thead>
					<tr>
						<th class="sp-tracks__num">#</th>
						<th>{{ t("library.sortTitle") }}</th>
						<th>{{ t("stemsPage.columnStems") }}</th>
					</tr>
				</thead>
				<tbody>
					<tr
						v-for="(track, i) in sectioned"
						:key="track.path"
						class="library__row"
						:class="{ 'library__row--current': previewTrack?.id === track.id }"
						:title="track.path"
						@dblclick="openPreview(track)"
					>
						<td class="sp-tracks__num library__num">
							<span class="library__num-text">{{ i + 1 }}</span>
							<button
								class="library__num-play sp-tracks__play"
								:title="t('stemsPage.preview.title')"
								@click.stop="openPreview(track)"
							>
								<i class="material-icons">graphic_eq</i>
							</button>
						</td>
						<td>
							<div class="sp-title">
								<img
									v-if="coverUrl(track)"
									:src="coverUrl(track)!"
									class="sp-title__img"
									loading="lazy"
									alt=""
									@error="onCoverErr(track)"
								/>
								<span v-else class="sp-title__img library__cover-placeholder"
									><i class="material-icons">music_note</i></span
								>
								<div class="sp-title__text">
									<span class="sp-title__name">
										{{ track.title }}
										<span v-if="isNew(track)" class="library__new ml-1"
											>NEW</span
										>
									</span>
									<span class="sp-title__sub">{{
										splitArtists(track.artist).join(", ")
									}}</span>
								</div>
							</div>
						</td>
						<td>
							<div class="stem-tags stem-tags--list">
								<button
									v-for="role in STEM_ROLES"
									:key="role"
									class="stem-tag"
									:style="{ '--stem': `var(--stem-${role})` }"
									:class="{
										'is-ready': hasStem(track, role),
										'is-busy': isSeparatingRole(track, role),
									}"
									:disabled="
										hasStem(track, role) || isSeparatingRole(track, role)
									"
									:title="
										hasStem(track, role)
											? t(`stemsPage.roles.${role}`)
											: t('stemsPage.separate') +
												': ' +
												t(`stemsPage.roles.${role}`)
									"
									@click.stop="onRoleIconClick(track, role)"
								>
									{{ STEM_TAG[role] }}
								</button>
							</div>
						</td>
					</tr>
				</tbody>
			</table>
		</div>
	</div>
</template>

<style scoped>
.stems-page__intro {
	margin-bottom: 1rem;
	opacity: 0.75;
	font-size: 0.9rem;
	max-width: 640px;
}
/* le schede fuori dallo schermo non si disegnano: 280px è la loro altezza senza margini */
.stems-page .library__card {
	content-visibility: auto;
	contain-intrinsic-size: auto 280px;
}
.stems-page__scan {
	display: flex;
	align-items: center;
	gap: 0.6rem;
	margin-bottom: 1rem;
}
.stems-page__scan-result {
	font-size: 0.85rem;
	opacity: 0.75;
}
.stems-page__account-banner {
	display: flex;
	flex-direction: column;
	justify-content: center;
	gap: 0.5rem;
	padding: 1rem 1.25rem;
	border-radius: 8px;
	background: var(--surface);
	font-size: 0.875rem;
}
.stems-page__account-row {
	display: flex;
	align-items: center;
	flex-wrap: wrap;
	gap: 0.25rem 0.75rem;
}
.stems-page__account-sub {
	color: var(--muted-foreground);
	font-size: 0.8125rem;
}
.stems-page__account-meter {
	height: 4px;
	border-radius: 2px;
	background: color-mix(in srgb, var(--foreground) 12%, transparent);
	overflow: hidden;
}
.stems-page__account-meter-fill {
	height: 100%;
	border-radius: 2px;
	background: var(--primary-color);
}
.stems-page__account-minutes strong {
	font-size: 1.1rem;
}
.stems-page__account-of {
	opacity: 0.6;
}
.stems-page__account-plan {
	margin-left: auto;
	flex-shrink: 0;
	font-size: 0.75rem;
	text-transform: uppercase;
	letter-spacing: 0.05em;
	opacity: 0.5;
	padding: 0.15rem 0.5rem;
	border-radius: 4px;
	background: var(--bg-panel, rgba(128, 128, 128, 0.1));
}
.stems-page__connect {
	display: flex;
	align-items: center;
	gap: 1rem;
	padding: 1rem 1.25rem;
	border-radius: 8px;
	background: var(--surface);
}
.stems-page__connect-icon {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 48px;
	height: 48px;
	flex-shrink: 0;
	border-radius: 9999px;
	background: linear-gradient(135deg, #e91e63, #7b1fa2);
	color: #fff;
}
.stems-page__connect-title {
	margin: 0;
	font-weight: 700;
}
.stems-page__connect-text {
	margin: 0.125rem 0 0;
	font-size: 0.875rem;
	color: var(--muted-foreground);
}
.stems-page__connect-btn {
	flex-shrink: 0;
	margin-left: auto;
	padding: 0.5rem 1.25rem;
	border-radius: 9999px;
	background: var(--foreground, #fff);
	color: var(--main-background, #121212);
	font-size: 0.875rem;
	font-weight: 700;
	white-space: nowrap;
	text-decoration: none;
	transition: transform 100ms ease;
}
.stems-page__connect-btn:hover {
	transform: scale(1.04);
}
.stems-page__account-error {
	font-size: 0.8rem;
	color: var(--fg-muted, #888);
	margin-bottom: 0.75rem;
}
.stems-page__missing {
	display: flex;
	flex-wrap: wrap;
	align-items: center;
	gap: 0.375rem;
	margin: -0.5rem 0 1rem;
}
.stems-page__missing-item {
	display: inline-flex;
	align-items: center;
	gap: 0.125rem;
	padding: 0.25rem 0.75rem 0.25rem 0.375rem;
	border: 0;
	border-radius: 999px;
	background: var(--secondary-background);
	color: var(--foreground);
	font: inherit;
	font-weight: 700;
	cursor: grab;
}
.stems-page__missing-item:hover:enabled {
	background: var(--surface-hover);
}
.stems-page__missing-item:disabled {
	cursor: default;
	opacity: 0.5;
}
.stems-page__missing-item .material-icons {
	font-size: 16px;
	opacity: 0.6;
}
.stems-page__scan-activity {
	margin-bottom: 1rem;
	max-width: 480px;
}
.stems-page__scan-activity-label {
	font-size: 0.8rem;
	opacity: 0.8;
	margin-bottom: 0.3rem;
	white-space: nowrap;
	overflow: hidden;
	text-overflow: ellipsis;
}
.stems-page__eta {
	opacity: 0.65;
	margin-left: 0.25rem;
}
.stems-page__progress-bar {
	height: 4px;
	border-radius: 2px;
	background: var(--secondary-background);
	overflow: hidden;
}
.stems-page__progress-bar-fill {
	height: 100%;
	background: var(--primary-color);
	border-radius: 2px;
	transition: width 0.25s ease;
}
.stems-page {
	padding: 0 10px;
}
@keyframes stems-page-pulse {
	0%,
	100% {
		opacity: 0.4;
	}
	50% {
		opacity: 1;
	}
}
/* targhette stems: stesso stile del badge STEMS della Libreria */
.stems-page__w-stems {
	width: 200px;
}
.stem-tags {
	display: flex;
	align-items: center;
	gap: 4px;
	margin-bottom: 0.4rem;
}
.stem-tags--list {
	gap: 6px;
	margin-bottom: 0;
}
/* bordata, nel colore dello stem se c'è; grigia e tenue se
   manca (clic per separarlo) */
.stem-tag {
	display: inline-flex;
	align-items: center;
	justify-content: center;
	min-height: 0;
	margin: 0;
	padding: 1px 4px;
	border: 1px solid color-mix(in srgb, var(--muted-foreground) 45%, transparent);
	border-radius: 3px;
	background: transparent;
	color: var(--muted-foreground);
	font-size: 10px;
	font-weight: 700;
	letter-spacing: 0.02em;
	line-height: normal;
	white-space: nowrap;
	cursor: pointer;
	transition:
		border-color 100ms ease,
		color 100ms ease;
}
.stem-tag:hover:not(:disabled) {
	border-color: var(--stem);
	color: var(--stem);
}
.stem-tag.is-ready {
	border-color: var(--stem);
	color: var(--stem);
	opacity: 1;
	cursor: default;
}
.stem-tag.is-busy {
	border-color: var(--stem);
	color: var(--stem);
	cursor: wait;
	animation: stems-page-pulse 1s ease-in-out infinite;
}
@media (prefers-reduced-motion: reduce) {
	.stem-tag.is-busy {
		animation: none;
	}
}
.stems-page__progress {
	margin-top: 0.3rem;
	font-size: 0.75rem;
	opacity: 0.75;
}
.btn-small {
	padding: 0.25rem 0.5rem;
	font-size: 0.8rem;
}
.library__card-badges {
	display: flex;
	align-items: center;
	gap: 0.25rem;
}
</style>

<style>
/* Stems: full-width come la libreria */
#container.container--wide {
	max-width: none;
	padding: 1.25rem 1.5rem;
}
</style>
