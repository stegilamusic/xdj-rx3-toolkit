// SPDX-License-Identifier: GPL-3.0-only
//
// Pagina Samples: la banca su una riga, i pad come sulla console, con l'onda
// del loro suono, e le impostazioni del pad scelto accanto. I dati e i comandi
// restano quelli di samples.js: qui si spostano gli elementi e si disegnano le
// onde. Lo stile è in bridge.css.

(function () {
	const BARS = 48;
	const grid = document.getElementById("pad-grid");
	const inspector = document.getElementById("inspector");

	// La banca: scelta, nome e comandi in fila. Lo stato sta accanto al pulsante
	// che la salva, e il volume sotto i pad.
	const save = document.getElementById("bank-save");
	const state = document.getElementById("bank-state");
	const activate = document.getElementById("bank-activate");
	const names = document.getElementById("bank-name").parentElement;
	const heading = state.closest(".spread");
	const saving = document.createElement("div");
	saving.className = "row";
	save.replaceWith(saving);
	saving.append(state, save);
	names.prepend(document.getElementById("bank-pick"));
	document.getElementById("bank-new").before(activate);
	heading.remove();

	const size = document.getElementById("bank-size");
	const pads = size.closest(".card");
	document.getElementById("samples-stop").parentElement.append(size);
	pads.querySelector(".spread").remove();
	pads.querySelector(".lede").remove();
	pads.append(document.querySelector(".bank-playback"));

	/** Il suono di un pad ridotto a poche altezze, da 0 a 1. */
	async function measure(pad) {
		// senza passare da rx3.ask: un'onda che manca non è un errore da mostrare
		const answer = await window.pywebview.api.samples_audition(
			pad.source || pad.audioPath,
			pad.start,
			pad.source ? pad.seconds : null
		);
		if (!answer?.ok) return null;
		const bytes = Uint8Array.from(atob(answer.value.audio), (c) =>
			c.charCodeAt(0)
		);
		const sound = await new OfflineAudioContext(1, 1, 44100).decodeAudioData(
			bytes.buffer
		);
		const samples = sound.getChannelData(0);
		const step = samples.length / BARS;
		const heights = Array.from({ length: BARS }, (_, bar) => {
			let peak = 0;
			for (let i = Math.floor(bar * step); i < (bar + 1) * step; i += 4)
				peak = Math.max(peak, Math.abs(samples[i] ?? 0));
			return peak;
		});
		const loudest = Math.max(...heights, 0.001);
		return heights.map((height) => height / loudest);
	}

	const keyOf = (pad) =>
		pad.source || pad.audioPath
			? JSON.stringify([pad.source || pad.audioPath, pad.start, pad.seconds])
			: "";
	const known = new Map();
	/** un suono per volta: ognuno passa da FFmpeg */
	let queue = Promise.resolve();
	function heightsOf(pad) {
		const key = keyOf(pad);
		if (!known.has(key)) {
			queue = queue.then(() => measure(pad)).catch(() => null);
			known.set(key, queue);
		}
		return known.get(key);
	}

	const SVG = "http://www.w3.org/2000/svg";
	function wave(pad) {
		const box = document.createElement("span");
		box.className = "pad-wave";
		box.setAttribute("aria-hidden", "true");
		box.style.setProperty("--seconds", `${pad.seconds}s`);
		const svg = document.createElementNS(SVG, "svg");
		svg.setAttribute("viewBox", `0 0 ${BARS} 100`);
		svg.setAttribute("preserveAspectRatio", "none");
		const path = document.createElementNS(SVG, "path");
		svg.append(path);
		box.append(svg);
		void heightsOf(pad).then((heights) => {
			path.setAttribute(
				"d",
				(heights ?? Array(BARS).fill(0))
					.map((height, bar) => {
						const half = Math.max(1, height * 46);
						return `M${bar + 0.5} ${50 - half}V${50 + half}`;
					})
					.join("")
			);
		});
		return box;
	}

	let current = null;
	function drawTiles(values) {
		[...grid.children].forEach((tile, index) => {
			const pad = values[index];
			if (!pad) return;
			tile.dataset.mode = pad.mode;
			const badge = tile.querySelector(".badge");
			if (badge) badge.title = badge.textContent;
			const meter = tile.querySelector(".meter");
			if (meter) meter.replaceWith(wave(pad));
		});
	}
	function drawInspector() {
		if (!current) return;
		const loaded = Boolean(keyOf(current));
		inspector.dataset.empty = String(!loaded);
		inspector.style.setProperty("--pad-colour", current.colour);
		inspector
			.querySelector("#sample-pick")
			?.classList.toggle("primary", !loaded);
		if (loaded && !inspector.querySelector(".pad-wave"))
			inspector.querySelector("h2").after(wave(current));
	}
	new MutationObserver(drawInspector).observe(inspector, { childList: true });

	// samples.js lo chiama ogni volta che disegna i pad o ne parte uno
	const setPads = window.rx3mock.setPads;
	window.rx3mock.setPads = (values, chosen, playing) => {
		setPads(values, chosen, playing);
		current = values[chosen];
		inspector.dataset.playing = String((playing[chosen] ?? -1) >= 0);
		drawTiles(values);
	};
})();
