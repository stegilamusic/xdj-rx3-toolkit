// Rilevamento di BPM e tonalità per la Libreria.
// L'audio viene decodificato da Chromium (MP3, FLAC, AAC/M4A, WAV, OGG...) e analizzato in un worker.

// v2: riprova anche i brani rimasti senza BPM/tonalità con la versione precedente
// v3: tonalità votata da più profili (più affidabile su pop, latino, reggaeton)
export const ANALYSIS_VERSION = 3;

const SAMPLE_RATE = 44100;
const RHYTHM_SECONDS = 60;
const TONAL_SECONDS = 150;

export interface AnalysisResult {
	bpm: number | null;
	key: string | null;
}

interface Pending {
	resolve: (r: AnalysisResult) => void;
	reject: (e: Error) => void;
}

let workers: Worker[] = [];
let nextWorker = 0;
let nextId = 1;
const pending = new Map<number, Pending>();

function getWorker(): Worker {
	if (!workers.length) {
		const count = Math.max(
			1,
			Math.min(2, (navigator.hardwareConcurrency || 2) - 1)
		);
		for (let i = 0; i < count; i++) {
			const w = new Worker(
				new URL("./library-analysis.worker.ts", import.meta.url),
				{ type: "module" }
			);
			w.onmessage = (ev) => {
				const { id, bpm, key, error } = ev.data;
				const p = pending.get(id);
				if (!p) return;
				pending.delete(id);
				if (error) p.reject(new Error(error));
				else p.resolve({ bpm, key });
			};
			workers.push(w);
		}
	}
	const w = workers[nextWorker % workers.length];
	nextWorker++;
	return w;
}

export function workerCount(): number {
	return Math.max(1, Math.min(2, (navigator.hardwareConcurrency || 2) - 1));
}

/** Chiude i worker (libera la memoria del modulo WebAssembly). */
export function disposeAnalysis() {
	workers.forEach((w) => w.terminate());
	workers = [];
	pending.forEach((p) => p.reject(new Error("annullato")));
	pending.clear();
}

/** Estrae una finestra centrale mono di `seconds` secondi mescolando i canali. */
function centralWindow(buffer: AudioBuffer, seconds: number): Float32Array {
	const len = Math.min(buffer.length, Math.round(seconds * buffer.sampleRate));
	const start = Math.max(0, Math.floor((buffer.length - len) / 2));
	const out = new Float32Array(len);
	const channels = buffer.numberOfChannels;
	for (let c = 0; c < channels; c++) {
		const data = buffer.getChannelData(c);
		for (let i = 0; i < len; i++) out[i] += data[start + i] / channels;
	}
	return out;
}

let decodeCtx: OfflineAudioContext | null = null;

export async function analyzeAudio(bytes: Uint8Array): Promise<AnalysisResult> {
	const arrayBuffer = bytes.buffer.slice(
		bytes.byteOffset,
		bytes.byteOffset + bytes.byteLength
	) as ArrayBuffer;
	if (!decodeCtx) decodeCtx = new OfflineAudioContext(1, 1, SAMPLE_RATE);
	const audio = await decodeCtx.decodeAudioData(arrayBuffer);

	const rhythm = centralWindow(audio, RHYTHM_SECONDS);
	const tonal = centralWindow(audio, TONAL_SECONDS);

	const id = nextId++;
	const worker = getWorker();
	return await new Promise<AnalysisResult>((resolve, reject) => {
		pending.set(id, { resolve, reject });
		worker.postMessage({ id, rhythm, tonal, sampleRate: audio.sampleRate }, [
			rhythm.buffer,
			tonal.buffer,
		]);
	});
}
