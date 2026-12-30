/**
 * Motore del pre-ascolto degli stems: carica il brano e i suoi stem separati,
 * li suona insieme e sincronizzati con la Web Audio API e permette di
 * accenderli/spegnerli in tempo reale.
 *
 * Gli stem di LALAL.AI sono complementari e allineati al campione:
 *   brano = voce + strumentale,   strumentale contiene la batteria.
 * Ogni combinazione di interruttori diventa quindi una somma con pesi:
 *   uscita = gv·V + gi·I + gd·D
 * dove la batteria "spenta" con lo strumentale acceso vale −1 (la si toglie
 * dallo strumentale) e "accesa" con lo strumentale spento vale +1 (la si
 * aggiunge da sola). Se manca lo strumentale lo si ricava dal brano (O − V),
 * se mancano voce e strumentale la batteria si toglie direttamente dal brano.
 */

export type StemRole = "vocals" | "instrumental" | "drums";
export type SourceKey = StemRole | "original";
export type Toggles = Record<StemRole, boolean>;

let ctx: AudioContext | null = null;
function audioContext() {
	// latenza minima: il suono esce appena si preme PLAY
	if (!ctx) ctx = new AudioContext({ latencyHint: "interactive" });
	return ctx;
}

/**
 * Tempo del contesto audio "liscio": currentTime avanza a blocchi, quindi chi
 * disegna a 60 fps (la waveform che scorre) vedrebbe scatti. Si parte
 * dall'ultimo timestamp d'uscita e si aggiunge il tempo trascorso da allora.
 */
function smoothTime(c: AudioContext = audioContext()) {
	if (c.state !== "running" || typeof c.getOutputTimestamp !== "function")
		return c.currentTime;
	const ts = c.getOutputTimestamp();
	if (ts.contextTime == null || ts.performanceTime == null)
		return c.currentTime;
	const t = ts.contextTime + (performance.now() - ts.performanceTime) / 1000;
	// il timestamp d'uscita è in ritardo della latenza: niente salti all'indietro
	return Math.max(
		t,
		c.currentTime - (c.outputLatency || c.baseLatency || 0) - 0.05
	);
}

async function fetchBuffer(url: string, signal: AbortSignal) {
	const res = await fetch(url, { signal });
	if (!res.ok) return null;
	const data = await res.arrayBuffer();
	return await audioContext().decodeAudioData(data);
}

export interface LoadedStems {
	buffers: Partial<Record<SourceKey, AudioBuffer>>;
	duration: number;
	/** stem che si possono accendere/spegnere */
	roles: StemRole[];
}

export async function loadStems(
	trackId: number,
	signal: AbortSignal
): Promise<LoadedStems> {
	const roles: StemRole[] = ["vocals", "instrumental", "drums"];
	const stemBufs = await Promise.all(
		roles.map((r) =>
			fetchBuffer(`rx3-audio://stem/${trackId}/${r}`, signal).catch(() => null)
		)
	);
	const buffers: LoadedStems["buffers"] = {};
	roles.forEach((r, i) => {
		const b = stemBufs[i];
		if (b) buffers[r] = b;
	});
	// il brano originale serve sempre: ricava lo strumentale quando manca, e
	// permette il confronto A/B fra il file vero e gli stems ricombinati
	const o = await fetchBuffer(`rx3-audio://track/${trackId}`, signal).catch(
		() => null
	);
	if (o) buffers.original = o;
	else if (!buffers.instrumental) throw new Error("audio");
	const available = roles.filter((r) => buffers[r]);
	// con la sola voce, lo strumentale è comunque disponibile (brano − voce)
	if (buffers.vocals && !buffers.instrumental)
		available.splice(1, 0, "instrumental");
	const duration = Math.max(
		...Object.values(buffers).map((b) => (b as AudioBuffer).duration)
	);
	return { buffers, duration, roles: available };
}

/** pesi di ogni sorgente per la combinazione di interruttori */
export function gainsFor(
	loaded: LoadedStems,
	on: Toggles
): Partial<Record<SourceKey, number>> {
	const b = loaded.buffers;
	const gv = on.vocals ? 1 : 0;
	const gi = on.instrumental ? 1 : 0;
	const gd = b.drums
		? b.vocals || b.instrumental
			? gi
				? on.drums
					? 0
					: -1
				: on.drums
					? 1
					: 0
			: on.drums
				? 0
				: -1
		: 0;
	const g: Partial<Record<SourceKey, number>> = {};
	if (b.instrumental) {
		if (b.vocals) g.vocals = gv;
		g.instrumental = gi;
	} else if (b.vocals) {
		// strumentale ricavato: gi·(O − V) + gv·V
		g.original = gi;
		g.vocals = gv - gi;
	} else {
		g.original = 1;
	}
	if (b.drums) g.drums = gd;
	return g;
}

/** Lettore: sorgenti sincronizzate, ognuna col suo guadagno. */
export class StemPlayer {
	private nodes: {
		src: AudioBufferSourceNode;
		gain: GainNode;
		key: SourceKey;
	}[] = [];
	private master: GainNode;
	private startedAt = 0;
	private offset = 0;
	playing = false;
	onEnded: (() => void) | null = null;

	constructor(
		private loaded: LoadedStems,
		private gains: Partial<Record<SourceKey, number>>
	) {
		const c = audioContext();
		this.master = c.createGain();
		this.master.connect(c.destination);
	}

	get duration() {
		return this.loaded.duration;
	}

	get position() {
		if (!this.playing) return this.offset;
		return Math.min(
			this.duration,
			Math.max(this.offset, this.offset + (smoothTime() - this.startedAt))
		);
	}

	async play() {
		if (this.playing) return;
		const c = audioContext();
		if (c.state === "suspended") await c.resume();
		if (this.offset >= this.duration - 0.05) this.offset = 0;
		const when = c.currentTime + 0.015;
		this.nodes = [];
		for (const [key, buf] of Object.entries(this.loaded.buffers) as [
			SourceKey,
			AudioBuffer,
		][]) {
			const src = c.createBufferSource();
			src.buffer = buf;
			const gain = c.createGain();
			gain.gain.value = this.gains[key] ?? 0;
			src.connect(gain).connect(this.master);
			src.start(when, Math.min(this.offset, buf.duration));
			this.nodes.push({ src, gain, key });
		}
		const first = this.nodes[0]?.src;
		if (first)
			first.onended = () => {
				if (this.playing && this.position >= this.duration - 0.1) {
					this.stopNodes();
					this.playing = false;
					this.offset = 0;
					this.onEnded?.();
				}
			};
		this.startedAt = when;
		this.playing = true;
	}

	pause() {
		if (!this.playing) return;
		this.offset = this.position;
		this.stopNodes();
		this.playing = false;
	}

	seek(seconds: number) {
		const was = this.playing;
		if (was) {
			this.stopNodes();
			this.playing = false;
		}
		this.offset = Math.max(0, Math.min(this.duration, seconds));
		if (was) this.play();
	}

	/** cambia i pesi con una breve rampa, senza click */
	setGains(gains: Partial<Record<SourceKey, number>>) {
		this.gains = gains;
		const now = audioContext().currentTime;
		for (const n of this.nodes)
			n.gain.gain.setTargetAtTime(gains[n.key] ?? 0, now, 0.015);
	}

	private stopNodes() {
		for (const n of this.nodes) {
			n.src.onended = null;
			try {
				n.src.stop();
			} catch {
				/* già fermata */
			}
			n.src.disconnect();
			n.gain.disconnect();
		}
		this.nodes = [];
	}

	destroy() {
		this.stopNodes();
		this.playing = false;
		this.master.disconnect();
	}
}

/* ---------- waveform a 3 bande (bassi / medi / alti) ---------- */

export interface Bands {
	low: Float32Array;
	mid: Float32Array;
	high: Float32Array;
	/** colonne al secondo (la vista ingrandita che scorre ne ha bisogno di tante) */
	rate: number;
}

/** risoluzione della waveform: una colonna ogni 10 ms */
const WAVE_RATE = 100;

/**
 * Calcola la waveform a 3 bande della combinazione attuale con un rendering
 * offline a bassa frequenza di campionamento: tre filtri (passa-basso,
 * passa-banda, passa-alto) e, per ogni colonna, il picco di ogni banda.
 */
export async function computeBands(
	loaded: LoadedStems,
	gains: Partial<Record<SourceKey, number>>
): Promise<Bands> {
	const rate = 11025;
	const length = Math.max(1, Math.ceil(loaded.duration * rate));
	const off = new OfflineAudioContext(3, length, rate);
	const mix = off.createGain();
	for (const [key, buf] of Object.entries(loaded.buffers) as [
		SourceKey,
		AudioBuffer,
	][]) {
		const g = gains[key] ?? 0;
		if (!g) continue;
		const src = off.createBufferSource();
		src.buffer = buf;
		const gain = off.createGain();
		gain.gain.value = g;
		src.connect(gain).connect(mix);
		src.start(0);
	}
	const merger = off.createChannelMerger(3);
	const filt = (type: BiquadFilterType, freq: number, q = 0.707) => {
		const f = off.createBiquadFilter();
		f.type = type;
		f.frequency.value = freq;
		f.Q.value = q;
		return f;
	};
	const low = filt("lowpass", 200);
	const midA = filt("highpass", 200);
	const midB = filt("lowpass", 2500);
	const high = filt("highpass", 2500);
	mix.connect(low).connect(merger, 0, 0);
	mix.connect(midA).connect(midB).connect(merger, 0, 1);
	mix.connect(high).connect(merger, 0, 2);
	merger.connect(off.destination);
	const out = await off.startRendering();

	const bins = Math.max(1, Math.ceil(loaded.duration * WAVE_RATE));
	const peaks = (ch: Float32Array) => {
		const res = new Float32Array(bins);
		const step = ch.length / bins;
		for (let i = 0; i < bins; i++) {
			const a = Math.floor(i * step);
			const b = Math.min(ch.length, Math.floor((i + 1) * step));
			let m = 0;
			for (let j = a; j < b; j++) {
				const v = ch[j] < 0 ? -ch[j] : ch[j];
				if (v > m) m = v;
			}
			res[i] = m;
		}
		return res;
	};
	return {
		low: peaks(out.getChannelData(0)),
		mid: peaks(out.getChannelData(1)),
		high: peaks(out.getChannelData(2)),
		rate: bins / loaded.duration,
	};
}
