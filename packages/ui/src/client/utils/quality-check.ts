// Controllo qualità "Can I Mix It?" per un brano della libreria.
// Stessa pipeline dell'app originale (js/app.js → handleFile), senza la sua interfaccia.

// @ts-ignore: moduli JS originali senza tipi
import {
	detectFormat,
	parseFileHeaders,
	analyzeContainer,
} from "@/vendor/can-i-mix-it/parsers.js";
// @ts-ignore
import {
	analyzeResampling,
	detectFakeLossless,
} from "@/vendor/can-i-mix-it/analysis.js";
// @ts-ignore
import { computeVerdict } from "@/vendor/can-i-mix-it/scoring.js";
// @ts-ignore
import { setLocale } from "@/vendor/can-i-mix-it/i18n.js";

/** Da incrementare se cambia il modo di calcolare il punteggio. */
export const QUALITY_VERSION = 1;

export interface QualityPenalty {
	cat: string;
	id: string;
	key: string;
	pts: number;
	sev: "crit" | "warn";
	detail: string;
}

export interface QualityResult {
	score: number;
	verdictText: string;
	verdictDetail: string;
	clubCompliance: "pass" | "warning" | "fail";
	qualityLabel: string;
	qualityEquiv: string;
	penalties: QualityPenalty[];
	warnings: string[];
	cutoffHz: number;
	lufs: number;
	truePeakDb: number;
	dr: number;
	sampleRate: number;
	bitDepth?: number;
	bitrateReal: number;
	/** segnale mono per lo spettrogramma */
	mono: Float32Array;
}

function runWorker(
	mono: Float32Array,
	L: Float32Array,
	R: Float32Array,
	sr: number,
	isMono: boolean
): Promise<any> {
	return new Promise((resolve, reject) => {
		const worker = new Worker(
			new URL("../vendor/can-i-mix-it/worker.js", import.meta.url)
		);
		const monoData = mono.buffer.slice(0);
		const leftData = L.buffer.slice(0);
		const rightData = isMono ? leftData : R.buffer.slice(0);
		worker.onmessage = (e) => {
			if (e.data.type === "result") {
				worker.terminate();
				const spectral = e.data.spectralResult;
				if (spectral.freqs) spectral.freqs = new Float64Array(spectral.freqs);
				if (spectral.psd) spectral.psd = new Float64Array(spectral.psd);
				resolve({ ...e.data, spectralResult: spectral });
			} else if (e.data.type === "error") {
				worker.terminate();
				reject(new Error(e.data.error));
			}
		};
		worker.onerror = (err) => {
			worker.terminate();
			reject(new Error(err.message || "worker error"));
		};
		worker.postMessage({
			type: "analyze",
			data: { monoData, leftData, rightData, sr, isMono },
		});
	});
}

export async function analyzeQuality(
	bytes: Uint8Array,
	filename: string,
	locale = "it"
): Promise<QualityResult> {
	setLocale(locale);
	const fullBuffer = bytes.buffer.slice(
		bytes.byteOffset,
		bytes.byteOffset + bytes.byteLength
	) as ArrayBuffer;
	const ext = (filename.split(".").pop() || "").toLowerCase();

	const formatInfo = detectFormat(
		new Uint8Array(fullBuffer, 0, Math.min(fullBuffer.byteLength, 65536)),
		"",
		ext
	);
	const headers = parseFileHeaders(fullBuffer, ext);

	// decodifica alla frequenza nativa del file (se nota), così lo spettro non viene ricampionato
	const nativeSr: number = headers.sampleRate > 0 ? headers.sampleRate : 44100;
	const ctx = new OfflineAudioContext(2, 1, nativeSr);
	const audioBuffer = await ctx.decodeAudioData(fullBuffer.slice(0));

	const meta = analyzeContainer(
		{ name: filename, size: bytes.byteLength },
		formatInfo,
		audioBuffer,
		headers
	);
	const sr =
		headers.sampleRate > 0 ? headers.sampleRate : audioBuffer.sampleRate;
	const L = audioBuffer.getChannelData(0);
	const isMono = audioBuffer.numberOfChannels === 1;
	const R = isMono ? L : audioBuffer.getChannelData(1);
	const mono = new Float32Array(L.length);
	if (isMono) mono.set(L);
	else for (let i = 0; i < L.length; i++) mono[i] = (L[i] + R[i]) * 0.5;

	const r = await runWorker(mono, L, R, sr, isMono);
	const resampResult = analyzeResampling(r.spectralResult, meta);
	const fakeLosslessResult = detectFakeLossless(r.spectralResult, meta);
	const verdict = computeVerdict(
		meta,
		r.timeResult,
		r.stereoResult,
		r.spectralResult,
		resampResult,
		r.artifactsResult,
		r.lufsResult,
		fakeLosslessResult
	);

	return {
		score: verdict.score100,
		verdictText: verdict.verdictText,
		verdictDetail: verdict.verdictDetail,
		clubCompliance: verdict.clubCompliance,
		qualityLabel: verdict.qualityLabel,
		qualityEquiv: verdict.qualityEquiv,
		penalties: verdict.penalties,
		warnings: verdict.warnings,
		cutoffHz: r.spectralResult.effectiveCutoff,
		lufs: r.lufsResult.integrated,
		truePeakDb: r.timeResult.truePeakDb,
		dr: r.timeResult.drValue,
		sampleRate: sr,
		bitDepth: meta.bitDepth,
		bitrateReal: meta.bitrateReal,
		mono,
	};
}
