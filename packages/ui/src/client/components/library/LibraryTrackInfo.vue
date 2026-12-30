<script setup lang="ts">
import { isPlaying, play } from "@/utils/library-player";
import { openPlaylistMenu } from "@/utils/library-playlists";
import {
	analyzeQuality,
	QUALITY_VERSION,
	type QualityResult,
} from "@/utils/quality-check";
// @ts-ignore: modulo JS originale di Can I Mix It?
import { generateSpectrogram } from "@/vendor/can-i-mix-it/spectrogram.js";
import {
	computed,
	nextTick,
	onBeforeUnmount,
	onMounted,
	ref,
	watch,
} from "vue";
import { useI18n } from "vue-i18n";

export interface InfoTrack {
	id?: number;
	path: string;
	filename: string;
	folder?: string;
	size: number;
	title?: string;
	artist?: string;
	album?: string;
	genre?: string;
	year?: number;
	isrc?: string;
	duration?: number;
	bitrate?: number;
	sample_rate?: number;
	bits?: number;
	channels?: number;
	codec?: string;
	lossless?: number;
	bpm?: number;
	bpm_source?: "tag" | "analysis";
	key_source?: "tag" | "analysis";
	musical_key?: string;
	added_at?: number;
	quality_score?: number;
	quality_verdict?: string;
	_camelot: string;
}

const props = defineProps<{
	track: InfoTrack;
	queue?: InfoTrack[];
	coverSrc: string | null;
	keyName: string;
	keyStyle: Record<string, string>;
}>();
const emit = defineEmits<{
	(e: "close"): void;
	(
		e: "quality",
		payload: { path: string; score: number; verdict: string }
	): void;
	(e: "cover-error"): void;
}>();

const { t, locale } = useI18n();

const quality = ref<QualityResult | null>(null);
const qualityRunning = ref(false);
const qualityError = ref("");
const spectrogram = ref<HTMLCanvasElement | null>(null);

watch(
	() => props.track.path,
	() => {
		quality.value = null;
		qualityError.value = "";
	}
);

function formatSize(bytes?: number): string {
	if (!bytes) return "—";
	const i = Math.floor(Math.log(bytes) / Math.log(1024));
	return (
		(bytes / Math.pow(1024, i)).toFixed(i >= 3 ? 2 : 1) +
		" " +
		["B", "KB", "MB", "GB", "TB"][i]
	);
}
function formatDuration(sec?: number): string {
	if (!sec) return "—";
	const s = Math.round(sec);
	return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
}
function formatBpm(bpm?: number): string {
	if (!bpm) return "—";
	return Number.isInteger(bpm) ? String(bpm) : bpm.toFixed(1);
}
function source(s?: "tag" | "analysis") {
	return s === "analysis"
		? t("library.info.fromAnalysis")
		: s === "tag"
			? t("library.info.fromTag")
			: "";
}

const details = computed(() => {
	const tr = props.track;
	const rows: [string, string][] = [
		[t("library.artist"), tr.artist || "—"],
		[t("library.album"), tr.album || "—"],
		[t("library.year"), tr.year ? String(tr.year) : "—"],
		[t("library.info.genre"), tr.genre || "—"],
		[
			t("library.bpm"),
			tr.bpm ? `${formatBpm(tr.bpm)} ${source(tr.bpm_source)}` : "—",
		],
		[
			t("library.key"),
			props.keyName ? `${props.keyName} ${source(tr.key_source)}` : "—",
		],
		[t("library.duration"), formatDuration(tr.duration)],
		[
			t("library.format"),
			`${tr.codec || "—"}${tr.lossless ? " (lossless)" : ""}`,
		],
		[t("library.bitrate"), tr.bitrate ? `${tr.bitrate} kbps` : "—"],
		[
			t("library.info.sampleRate"),
			tr.sample_rate ? `${(tr.sample_rate / 1000).toFixed(1)} kHz` : "—",
		],
		[t("library.info.bitDepth"), tr.bits ? `${tr.bits} bit` : "—"],
		[t("library.info.channels"), tr.channels ? String(tr.channels) : "—"],
		[t("library.size"), formatSize(tr.size)],
		["ISRC", tr.isrc || "—"],
		[
			t("library.sortAdded"),
			tr.added_at ? new Date(tr.added_at * 1000).toLocaleDateString() : "—",
		],
	];
	return rows;
});

const canPlay = computed(() => !!props.track.id);

function playThis() {
	play(props.track as any, props.queue as any);
}

function openInFolder() {
	window.api?.invoke("library:openInFolder", props.track.path);
}

function scoreColor(score: number) {
	return score >= 85
		? "#22c55e"
		: score >= 70
			? "#84cc16"
			: score >= 55
				? "#eab308"
				: score >= 35
					? "#f97316"
					: "#ef4444";
}

async function runQuality() {
	if (qualityRunning.value || !window.api) return;
	qualityRunning.value = true;
	qualityError.value = "";
	const path = props.track.path;
	try {
		const bytes: Uint8Array | null = await window.api.invoke(
			"library:readAudio",
			path
		);
		if (!bytes) throw new Error(t("library.info.readError"));
		const result = await analyzeQuality(
			bytes,
			props.track.filename,
			locale.value === "it" ? "it" : "en"
		);
		if (props.track.path !== path) return; // l'utente ha cambiato brano nel frattempo
		quality.value = result;
		await window.api.invoke("library:saveQuality", path, {
			score: result.score,
			verdict: result.verdictText,
			version: QUALITY_VERSION,
		});
		emit("quality", { path, score: result.score, verdict: result.verdictText });
		await nextTick();
		if (spectrogram.value) {
			generateSpectrogram(
				spectrogram.value,
				result.mono,
				result.sampleRate,
				result.cutoffHz
			);
		}
	} catch (e: any) {
		qualityError.value = e?.message || t("library.info.qualityError");
	} finally {
		qualityRunning.value = false;
	}
}

function onKey(e: KeyboardEvent) {
	if (e.key === "Escape") emit("close");
}
onMounted(() => window.addEventListener("keydown", onKey));
onBeforeUnmount(() => window.removeEventListener("keydown", onKey));
</script>

<template>
	<Teleport to="body">
		<div class="info-backdrop" @click.self="emit('close')">
			<div class="info-panel" role="dialog" aria-modal="true">
				<button
					class="info-close"
					:title="t('library.info.close')"
					@click="emit('close')"
				>
					<i class="material-icons">close</i>
				</button>

				<!-- Intestazione -->
				<div class="info-head">
					<div class="info-cover">
						<img
							v-if="coverSrc"
							:src="coverSrc"
							alt=""
							@error="emit('cover-error')"
						/>
						<div v-else class="info-cover-placeholder">
							<i class="material-icons">music_note</i>
						</div>
					</div>
					<div class="min-w-0 flex-1">
						<h2 class="info-title" :title="track.title">
							{{ track.title || track.filename }}
						</h2>
						<p class="mb-1 text-lg">
							{{ track.artist || t("library.unknownArtist") }}
						</p>
						<p class="secondary-text">
							{{ track.album || t("library.noAlbum")
							}}<template v-if="track.year"> · {{ track.year }}</template>
						</p>
						<div class="mt-3 flex flex-wrap items-center gap-2">
							<span
								class="info-badge"
								:class="{ 'info-badge--lossless': track.lossless }"
								>{{ track.codec }}</span
							>
							<span
								v-if="track._camelot"
								class="info-badge"
								:style="keyStyle"
								>{{ keyName }}</span
							>
							<span v-if="track.bpm" class="info-badge"
								>{{ formatBpm(track.bpm) }} BPM</span
							>
							<span
								v-if="track.quality_score != null"
								class="info-badge"
								:style="{ backgroundColor: scoreColor(track.quality_score) }"
							>
								{{ t("library.info.qualityShort") }} {{ track.quality_score }}
							</span>
						</div>
						<div class="mt-4 flex flex-wrap gap-2">
							<button
								v-if="canPlay"
								class="info-play"
								:title="t('globals.play_hint')"
								@click="playThis"
							>
								<i class="material-icons">{{
									isPlaying(track as any) ? "pause" : "play_arrow"
								}}</i>
							</button>
							<button
								class="btn btn-flat info-btn info-btn--outline"
								@click="openPlaylistMenu($event, [track.path])"
							>
								<i class="material-icons">playlist_add</i>
								{{ t("library.playlists.add") }}
							</button>
							<button
								class="btn btn-flat info-btn info-btn--outline"
								@click="openInFolder"
							>
								<i class="material-icons">folder_open</i>
								{{ t("library.openInFolder") }}
							</button>
						</div>
					</div>
				</div>

				<!-- Dettagli -->
				<dl class="info-grid">
					<template v-for="[label, value] in details" :key="label">
						<dt>{{ label }}</dt>
						<dd>{{ value }}</dd>
					</template>
					<dt>{{ t("library.info.path") }}</dt>
					<dd class="info-path">{{ track.path }}</dd>
				</dl>

				<!-- Qualità: Can I Mix It? -->
				<section class="info-quality">
					<h3 class="mb-2 text-xl font-bold">
						{{ t("library.info.qualityTitle") }}
					</h3>

					<template v-if="!quality">
						<p class="secondary-text mb-3">
							<template v-if="track.quality_score != null">
								{{
									t("library.info.lastScore", {
										score: track.quality_score,
										verdict: track.quality_verdict || "",
									})
								}}
							</template>
							<template v-else>{{ t("library.info.qualityDesc") }}</template>
						</p>
						<button
							class="btn btn-primary info-btn"
							:disabled="qualityRunning"
							@click="runQuality"
						>
							<i class="material-icons" :class="{ spin: qualityRunning }">{{
								qualityRunning ? "sync" : "graphic_eq"
							}}</i>
							{{
								qualityRunning
									? t("library.info.qualityRunning")
									: t("library.info.qualityRun")
							}}
						</button>
						<p v-if="qualityError" class="mt-2 text-sm text-red-500">
							{{ qualityError }}
						</p>
					</template>

					<template v-else>
						<div class="flex flex-wrap items-center gap-5">
							<div
								class="info-score"
								:style="{
									borderColor: scoreColor(quality.score),
									color: scoreColor(quality.score),
								}"
							>
								{{ quality.score }}
							</div>
							<div class="min-w-0 flex-1">
								<p class="text-lg font-bold">{{ quality.verdictText }}</p>
								<p class="secondary-text">{{ quality.verdictDetail }}</p>
								<p class="mt-1 text-sm">
									<b>{{ quality.qualityLabel }}</b>
									<span class="ml-1 opacity-75"
										>({{ quality.qualityEquiv }})</span
									>
								</p>
							</div>
						</div>

						<div class="info-metrics">
							<div>
								<span>{{ t("library.info.cutoff") }}</span>
								<b>{{
									quality.cutoffHz > 0
										? (quality.cutoffHz / 1000).toFixed(1) + " kHz"
										: "—"
								}}</b>
							</div>
							<div>
								<span>LUFS</span><b>{{ quality.lufs.toFixed(1) }}</b>
							</div>
							<div>
								<span>DR</span><b>{{ quality.dr }}</b>
							</div>
							<div>
								<span>True peak</span
								><b>{{ quality.truePeakDb.toFixed(1) }} dBTP</b>
							</div>
						</div>

						<ul v-if="quality.penalties.length" class="info-penalties">
							<li
								v-for="p in quality.penalties"
								:key="p.id"
								:class="`sev-${p.sev}`"
							>
								<i class="material-icons">{{
									p.sev === "crit" ? "error" : "warning"
								}}</i>
								<span class="flex-1">
									<b>{{ p.key }}</b>
									<span class="opacity-75"> — {{ p.detail }}</span>
								</span>
								<span class="font-bold"
									>−{{ p.pts === Infinity ? "∞" : p.pts }}</span
								>
							</li>
						</ul>
						<p v-else class="secondary-text mt-3">
							{{ t("library.info.noIssues") }}
						</p>

						<p
							v-for="w in quality.warnings"
							:key="w"
							class="secondary-text mt-2 text-xs"
						>
							{{ w }}
						</p>

						<h4 class="mb-2 mt-5 font-bold">
							{{ t("library.info.spectrogram") }}
						</h4>
						<canvas ref="spectrogram" class="info-spectrogram"></canvas>
						<p class="secondary-text mt-1 text-xs">
							{{ t("library.info.spectrogramHint") }}
						</p>
					</template>
				</section>
			</div>
		</div>
	</Teleport>
</template>

<style scoped>
.info-backdrop {
	position: fixed;
	inset: 0;
	z-index: 40;
	display: flex;
	align-items: center;
	justify-content: center;
	padding: 2rem 1rem;
	background: rgba(0, 0, 0, 0.6);
}
.info-panel {
	position: relative;
	width: 100%;
	max-width: 52rem;
	max-height: 100%;
	overflow-y: auto;
	padding: 1.75rem;
	border-radius: 0.5rem;
	background: var(--main-background);
	color: var(--foreground);
	box-shadow: 0 20px 60px rgba(0, 0, 0, 0.5);
}
.info-close {
	position: absolute;
	top: 0.75rem;
	right: 0.75rem;
	display: flex;
	border: 0;
	background: none;
	color: var(--foreground);
	opacity: 0.7;
	cursor: pointer;
}
.info-close:hover {
	opacity: 1;
}
.info-head {
	display: flex;
	flex-wrap: wrap;
	gap: 1.5rem;
	margin-bottom: 1.5rem;
}
.info-cover {
	width: 12rem;
	height: 12rem;
	flex-shrink: 0;
	border-radius: 0.25rem;
	overflow: hidden;
	background: var(--secondary-background);
}
.info-cover img {
	width: 100%;
	height: 100%;
	object-fit: cover;
}
.info-cover-placeholder {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 100%;
	height: 100%;
}
.info-cover-placeholder .material-icons {
	font-size: 64px;
	opacity: 0.3;
}
.info-title {
	margin: 0 2rem 0.25rem 0;
	font-size: 1.75rem;
	font-weight: 700;
	line-height: 1.2;
	overflow-wrap: anywhere;
}
.info-badge {
	padding: 2px 6px;
	border-radius: 3px;
	background: rgba(0, 0, 0, 0.7);
	color: #fff;
	font-size: 11px;
	font-weight: 700;
	letter-spacing: 0.02em;
}
.info-badge--lossless {
	background: var(--primary-color);
	color: var(--primary-text);
}
.info-btn {
	display: inline-flex;
	align-items: center;
	gap: 0.375rem;
}
.info-btn .material-icons {
	font-size: 20px;
}
.info-play {
	padding: 0;
	border: 0;
	display: flex;
	align-items: center;
	justify-content: center;
	width: 2rem;
	height: 2rem;
	border-radius: 9999px;
	background: var(--primary-color);
	color: var(--primary-text);
	cursor: pointer;
	user-select: none;
	transition: transform 50ms ease-in-out;
}
.info-play:active {
	transform: scale(0.95);
}
.info-btn--outline {
	border-color: var(--table-highlight);
}
.info-grid {
	display: grid;
	grid-template-columns: max-content 1fr;
	gap: 0.375rem 1.25rem;
	margin: 0 0 1.5rem;
	font-size: 0.875rem;
}
.info-grid dt {
	font-weight: 700;
	opacity: 0.7;
}
.info-grid dd {
	margin: 0;
	overflow-wrap: anywhere;
}
.info-path {
	user-select: text;
	font-family: ui-monospace, monospace;
	font-size: 0.8rem;
}
.info-quality {
	padding-top: 1.25rem;
	border-top: 1px solid var(--table-highlight);
}
.info-score {
	display: flex;
	align-items: center;
	justify-content: center;
	width: 4.5rem;
	height: 4.5rem;
	border: 4px solid;
	border-radius: 9999px;
	font-size: 1.5rem;
	font-weight: 700;
}
.info-metrics {
	display: grid;
	grid-template-columns: repeat(auto-fill, minmax(8rem, 1fr));
	gap: 0.75rem;
	margin-top: 1rem;
}
.info-metrics div {
	display: flex;
	flex-direction: column;
	padding: 0.5rem 0.75rem;
	border-radius: 0.25rem;
	background: var(--secondary-background);
}
.info-metrics span {
	font-size: 0.7rem;
	font-weight: 700;
	text-transform: uppercase;
	opacity: 0.7;
}
.info-penalties {
	margin: 1rem 0 0;
	padding: 0;
	list-style: none;
}
.info-penalties li {
	display: flex;
	align-items: center;
	gap: 0.5rem;
	padding: 0.4rem 0;
	border-bottom: 1px solid var(--table-highlight);
	font-size: 0.875rem;
}
.info-penalties .material-icons {
	font-size: 18px;
}
.info-penalties .sev-crit .material-icons {
	color: #ef4444;
}
.info-penalties .sev-warn .material-icons {
	color: #eab308;
}
.info-spectrogram {
	display: block;
	width: 100%;
	height: 220px;
	border-radius: 0.25rem;
	background: #000;
}
</style>
