// Worker per l'analisi di BPM e tonalità con Essentia (WebAssembly).
// Riceve finestre di audio mono a 44,1 kHz già decodificate dalla pagina.

// @ts-ignore: il pacchetto non fornisce tipi per i file in dist/
import { EssentiaWASM } from "essentia.js/dist/essentia-wasm.es.js";
// @ts-ignore
import Essentia from "essentia.js/dist/essentia.js-core.es.js";

let essentia: any = null;

async function getEssentia() {
	if (essentia) return essentia;
	// il runtime WebAssembly può finire di inizializzarsi dopo l'import
	for (let i = 0; i < 500 && !EssentiaWASM.calledRun; i++) {
		await new Promise((r) => setTimeout(r, 20));
	}
	essentia = new Essentia(EssentiaWASM);
	return essentia;
}

/** Porta i BPM nell'intervallo 70–180 (corregge gli errori di mezzo/doppio tempo). */
function normalizeBpm(bpm: number): number | null {
	if (!bpm || !isFinite(bpm)) return null;
	while (bpm < 70) bpm *= 2;
	while (bpm > 180) bpm /= 2;
	const r = Math.round(bpm);
	return Math.abs(bpm - r) < 0.15 ? r : Math.round(bpm * 10) / 10;
}

function detectBpm(e: any, signal: Float32Array): number | null {
	const vec = e.arrayToVector(signal);
	try {
		const r = e.RhythmExtractor2013(vec, 208, "degara", 40);
		let raw: number = r.bpm;
		// regressione lineare sui battiti: risoluzione molto più fine del valore stimato
		if (r.ticks && r.ticks.size() > 8) {
			const ticks: Float32Array = e.vectorToArray(r.ticks);
			const n = ticks.length;
			let sx = 0,
				sy = 0,
				sxx = 0,
				sxy = 0;
			for (let i = 0; i < n; i++) {
				sx += i;
				sy += ticks[i];
				sxx += i * i;
				sxy += i * ticks[i];
			}
			const fromTicks = 60 / ((n * sxy - sx * sy) / (n * sxx - sx * sx));
			if (isFinite(fromTicks) && Math.abs(fromTicks - raw) / raw < 0.04)
				raw = fromTicks;
		}
		return normalizeBpm(raw);
	} finally {
		vec.delete?.();
	}
}

/** profili di tonalità che votano (generali, non solo elettronica) */
const KEY_PROFILES = ["temperley", "noland", "diatonic", "bgate", "krumhansl"];

function detectKey(
	e: any,
	signal: Float32Array,
	sampleRate: number
): string | null {
	// ogni profilo vota la sua tonalità con la propria sicurezza; vince la
	// somma più alta. Un profilo solo (prima "edma", tarato sull'elettronica)
	// sbagliava spesso di una quinta o con la relativa minore sul pop.
	const score = new Map<string, number>();
	for (const profile of KEY_PROFILES) {
		const vec = e.arrayToVector(signal);
		try {
			const k = e.KeyExtractor(
				vec,
				true,
				4096,
				4096,
				12,
				3500,
				60,
				25,
				0.2,
				profile,
				sampleRate
			);
			if (!k?.key || k.strength < 0.1) continue;
			const name = k.key + (k.scale === "minor" ? "m" : "");
			score.set(name, (score.get(name) || 0) + k.strength);
		} catch {
			// un profilo che fallisce non vota
		} finally {
			vec.delete?.();
		}
	}
	let best: string | null = null;
	let top = 0;
	for (const [name, s] of score)
		if (s > top) {
			top = s;
			best = name;
		}
	return best;
}

self.onmessage = async (ev: MessageEvent) => {
	const { id, rhythm, tonal, sampleRate } = ev.data as {
		id: number;
		rhythm: Float32Array;
		tonal: Float32Array;
		sampleRate: number;
	};
	try {
		const e = await getEssentia();
		let bpm: number | null = null;
		let key: string | null = null;
		try {
			bpm = detectBpm(e, rhythm);
		} catch {
			bpm = null;
		}
		try {
			key = detectKey(e, tonal, sampleRate);
		} catch {
			key = null;
		}
		(self as any).postMessage({ id, bpm, key });
	} catch (err: any) {
		(self as any).postMessage({ id, error: String(err?.message || err) });
	}
};
