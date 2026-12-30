// SPDX-License-Identifier: MPL-2.0
//
// I tutorial e le anteprime della RX3, disegnati come il resto dell'app:
// riquadri arrotondati, copertine, targhette delle tonalità, verde per ciò che
// si tocca. Della console resta ciò che serve per orientarsi: onde al centro,
// schede a destra, fascia dei comandi sotto. Prende il posto di rx3-mock.js del
// toolkit: stesse funzioni, stessi passaggi. I colori sono in bridge.css.

(function () {
	const t = window.i18n.t;

	/** Tutto è disegnato su una base larga 1280, poi portato alla misura vera. */
	const WIDTH = 1280;
	const SCREEN = 800;
	const STEPS = 5;
	const STEP_MS = 5000;
	const FRAME_MS = 33;
	/** In ogni passaggio prima si vede il tocco, poi il suo effetto. */
	const TOUCH = 0.36;
	const BEATS_PER_MS = 128 / 60000;

	const EDGE = 16;
	const GAP = 12;
	const ROUND = 12;

	const HOT_CUES = [
		"#22c55e",
		"#ef4444",
		"#f59e0b",
		"#eab308",
		"#3b82f6",
		"#a855f7",
		"#14b8a6",
		"#ec4899",
	];
	const COVERS = [
		["#4c1df5", "#8ab4f8"],
		["#f1643c", "#6d28d9"],
		["#0f766e", "#1ed760"],
		["#a21caf", "#f43f5e"],
	];
	const STEMS = ["vocal", "inst", "drums"];
	// tonalità in ordine Camelot: 1A, 1B, 2A, 2B…
	const KEYS =
		"Abm B Ebm F# Bbm Db Fm Ab Cm Eb Gm Bb Dm F Am C Em G Bm D F#m A Dbm E".split(
			" "
		);
	/** Le tinte delle targhette in Libreria: CAMELOT_HUE in library-common.ts. */
	const HUES = [165, 145, 100, 45, 20, 0, 335, 305, 275, 230, 205, 182];
	const A_MINOR = 14;
	const E_FLAT_MINOR = 2;
	/** Il simbolo ♭♯ della console, in un riquadro 28×26: vedi key-match.svg. */
	const MATCH_GLYPH = new Path2D(
		"M9 6.5v12M9 13.2c1.6-1.9 4.6-1.6 4.6.7 0 1.9-2.3 3.4-4.6 4.6M17.4 7.6v10.8M21 6.6v10.8M15.6 11.4l7.2-1.9M15.6 15.6l7.2-1.9"
	);

	const reducedMotion = window.matchMedia("(prefers-reduced-motion: reduce)");

	// --- strumenti ------------------------------------------------------------

	function palette(canvas, light) {
		const style = getComputedStyle(canvas);
		const read = (name) => style.getPropertyValue(name).trim();
		const deck = (name) =>
			(light && read(`--deck-light-${name}`)) || read(`--deck-${name}`);
		return {
			font: read("--font-ui"),
			bg: deck("bg"),
			block: deck("block"),
			raised: deck("raised"),
			text: deck("text"),
			dim: deck("dim"),
			lane: deck("lane"),
			empty: deck("empty"),
			chip: deck("chip"),
			chipText: deck("chip-text"),
			tap: read("--accent-text"),
			stems: STEMS.map((name) => read(`--stem-${name}`)),
			match: Object.fromEntries(
				["green", "yellow", "orange", "red"].map((name) => [
					name,
					read(`--match-${name}`),
				])
			),
		};
	}

	function mix(hex, alpha) {
		return `${hex}${Math.round(alpha * 255)
			.toString(16)
			.padStart(2, "0")}`;
	}

	/** La targhetta di una tonalità ha gli stessi colori che ha in Libreria. */
	function keyColour(index) {
		const minor = index % 2 === 0;
		return `hsl(${HUES[index >> 1]}, 72%, ${minor ? 79 : 64}%)`;
	}

	/** Prepara il canvas ai pixel veri dello schermo: testo e bordi restano nitidi. */
	function surface(canvas, height) {
		const ratio = Math.min(window.devicePixelRatio || 1, 2);
		const width = Math.round((canvas.clientWidth || 720) * ratio);
		const pixels = Math.round((width * height) / WIDTH);
		if (canvas.width !== width || canvas.height !== pixels) {
			canvas.width = width;
			canvas.height = pixels;
		}
		canvas.drawnWidth = canvas.clientWidth;
		const p = canvas.getContext("2d");
		p.setTransform(width / WIDTH, 0, 0, width / WIDTH, 0, 0);
		p.clearRect(0, 0, WIDTH, height);
		return p;
	}

	/** Ridisegna quando cambia la larghezza, anche ad animazione ferma. */
	const sizes = new ResizeObserver((entries) => {
		for (const { target } of entries)
			if (target.clientWidth && target.clientWidth !== target.drawnWidth)
				target.redraw?.();
	});
	function keepSharp(canvas, redraw) {
		canvas.redraw = redraw;
		sizes.observe(canvas);
	}

	function noise(n) {
		const v = Math.sin(n * 127.1) * 43758.5453;
		return v - Math.floor(v);
	}

	/** Il volume di un brano finto alla battuta "beat", da 0 a 1. */
	function loudness(beat, seed) {
		const k = Math.floor(beat);
		const kick = Math.exp(-2.4 * (beat - k));
		const eighth = Math.floor(beat * 2);
		const phrase = 0.6 + 0.4 * noise(Math.floor(beat / 4) + seed * 13);
		const grain = 0.55 + 0.45 * noise(Math.round(beat * 16) + seed * 31);
		return Math.min(
			1,
			(0.62 * kick + 0.5 * noise(eighth + seed)) * phrase * grain + 0.1
		);
	}

	/** Le operazioni di disegno comuni a tutte le anteprime. */
	function pen(p, c) {
		function shape(x, y, w, h, radius) {
			p.beginPath();
			p.roundRect(x, y, w, h, Math.min(radius || 0, h / 2));
		}
		const d = {
			box(x, y, w, h, fill, radius = ROUND) {
				shape(x, y, w, h, radius);
				p.fillStyle = fill;
				p.fill();
			},
			ring(x, y, w, h, stroke, radius, width = 4) {
				shape(x, y, w, h, radius);
				p.strokeStyle = stroke;
				p.lineWidth = width;
				p.stroke();
			},
			dot(x, y, radius, fill) {
				p.beginPath();
				p.arc(x, y, radius, 0, Math.PI * 2);
				p.fillStyle = fill;
				p.fill();
			},
			text(value, x, y, size, options = {}) {
				const { colour = c.text, align = "left", weight = 700, max } = options;
				p.font = `${weight} ${size}px ${c.font}`;
				p.textAlign = align;
				p.textBaseline = "middle";
				p.fillStyle = colour;
				p.fillText(value, x, y + size * 0.04, max);
			},
			/** al posto di titoli e artisti */
			bar(x, y, w, colour = c.empty) {
				d.box(x, y - 5, w, 10, colour, 5);
			},
			cover(x, y, size, index) {
				const [from, to] = COVERS[index % COVERS.length];
				const fill = p.createLinearGradient(x, y, x + size, y + size);
				fill.addColorStop(0, from);
				fill.addColorStop(1, to);
				d.box(x, y, size, size, fill, size > 60 ? 10 : 6);
			},
			/** Un comando: bianco quando è attivo, come i filtri dell'app. */
			chip(x, y, w, h, label, options = {}) {
				const { on = false, size = 24, radius = h / 2, fill, ink } = options;
				d.box(x, y, w, h, fill ?? (on ? c.chip : c.raised), radius);
				if (label)
					d.text(label, x + w / 2, y + h / 2, size, {
						align: "center",
						colour: ink ?? (on ? c.chipText : c.text),
						max: w - 16,
					});
			},
			key(x, y, w, h, index, label = KEYS[index], size = 26) {
				d.chip(x, y, w, h, label, {
					size,
					radius: 8,
					fill: keyColour(index),
					ink: "#151515",
				});
			},
			/** La targhetta ♭♯ degli abbinamenti armonici. */
			match(x, y, name, scale = 1) {
				p.save();
				p.translate(x, y);
				p.scale(scale, scale);
				d.box(0, 0, 28, 26, c.match[name], 5);
				p.strokeStyle = "#151515";
				p.lineWidth = 1.8;
				p.lineCap = "round";
				p.lineJoin = "round";
				p.stroke(MATCH_GLYPH);
				p.restore();
			},
			/** Onda a barrette; "head" separa ciò che è già passato dal resto. */
			wave(x, y, w, h, options) {
				const { from = 0, perBeat = 80, seed = 1, head = 0 } = options;
				const { tint = c.text, level = 1, stride = 10 } = options;
				const beats = stride / perBeat;
				const thick = stride * 0.6;
				p.save();
				p.beginPath();
				p.rect(x, y, w, h);
				p.clip();
				p.fillStyle = tint;
				const last = Math.floor((from * perBeat + w) / stride);
				for (let k = Math.ceil(from / beats) - 1; k <= last; k++) {
					const at = k * stride - from * perBeat;
					const tall = Math.max(thick, loudness(k * beats, seed) * level * h);
					p.globalAlpha = at < head ? 0.32 : 0.92;
					p.beginPath();
					p.roundRect(x + at, y + (h - tall) / 2, thick, tall, thick / 2);
					p.fill();
				}
				p.restore();
			},
			/** Il comando da toccare: contorno verde e segno del dito. */
			tap(x, y, w, h, { time, finger = true, at, drop = -6, radius = h / 2 }) {
				const pulse = reducedMotion.matches ? 1 : (time % 1100) / 1100;
				d.ring(x - 6, y - 6, w + 12, h + 12, c.tap, radius + 6);
				if (!finger) return;
				const cx = at ?? x + w - 14;
				const cy = y + h + drop;
				d.dot(cx, cy, 17 + 17 * pulse, mix(c.tap, 0.45 * (1 - pulse)));
				p.save();
				p.shadowColor = "#00000099";
				p.shadowBlur = 12;
				d.dot(cx, cy, 16, "#ffffff");
				p.restore();
			},
			/** Abbassa tutto tranne le zone di cui parla il passaggio. */
			focus(height, zones) {
				p.beginPath();
				p.rect(0, 0, WIDTH, height);
				for (const [x, y, w, h, radius = ROUND] of zones)
					p.roundRect(x, y, w, h, radius);
				p.fillStyle = mix(c.bg, 0.66);
				p.fill("evenodd");
			},
			/** Tutto ciò che disegna "content" resta dentro lo schermo arrotondato. */
			screen(height, content) {
				p.save();
				shape(0, 0, WIDTH, height, 18);
				p.clip();
				d.box(0, 0, WIDTH, height, c.bg, 0);
				content();
				p.restore();
			},
		};
		return d;
	}

	// --- lo schermo principale della console ------------------------------------

	const LANE = { x: 208, h: 222 };
	const STRIP = { y: 484, h: 136, w: 618 };
	const laneY = (deck) => EDGE + deck * (LANE.h + GAP);
	const deckX = (deck) => EDGE + deck * (STRIP.w + GAP);
	/** Altezza dei tutorial: i due deck in basso non servono a spiegare niente. */
	const GUIDE = STRIP.y + STRIP.h + EDGE;
	/** Nei tutorial le schede sono più larghe, per leggerle anche in piccolo. */
	const SIDE = { guide: 252, still: 180 };

	const laneWidth = (side) => WIDTH - LANE.x - GAP - side - EDGE;

	function tabRect(index, side) {
		const w = (side - 10) / 2;
		return [
			WIDTH - EDGE - side + (index % 2) * (w + 10),
			318 + Math.floor(index / 2) * 82,
			w,
			72,
		];
	}

	/**
	 * view: tabs ({labels, on}), strip (disegna la fascia dei comandi), side,
	 * beat (scorrimento delle onde), tint (onda del deck 1 con un solo stem),
	 * centre (disegna al posto delle onde), decks (anche i due deck in basso).
	 */
	function mainScreen(p, c, d, view) {
		const { side, beat = 0 } = view;
		const width = laneWidth(side);

		[0, 1].forEach((deck) => {
			const y = laneY(deck);
			d.box(EDGE, y, 180, LANE.h, c.block);
			d.cover(EDGE + 14, y + 14, 88, deck);
			d.text(String(deck + 1), 164, y + 58, 40, {
				align: "center",
				weight: 800,
				colour: c.dim,
			});
			d.bar(EDGE + 14, y + 128, 146, c.dim);
			d.bar(EDGE + 14, y + 152, 96);
			d.key(
				EDGE + 14,
				y + 174,
				64,
				34,
				deck ? E_FLAT_MINOR : A_MINOR,
				undefined,
				20
			);
		});

		if (view.centre) {
			d.box(LANE.x, EDGE, width, LANE.h * 2 + GAP, c.lane);
			view.centre();
		} else {
			[0, 1].forEach((deck) => {
				const y = laneY(deck);
				const perBeat = 88;
				d.box(LANE.x, y, width, LANE.h, c.block);
				d.wave(LANE.x + 12, y + 26, width - 24, LANE.h - 52, {
					from: beat + 64 + deck * 32,
					perBeat,
					seed: deck * 17 + 3,
					head: width / 2 - 12,
					stride: 11,
					tint: deck === 0 ? view.tint : undefined,
				});
				d.box(LANE.x + width / 2 - 3, y + 12, 5, LANE.h - 24, c.tap, 3);
			});
		}

		const fx = WIDTH - EDGE - side;
		const middle = { align: "center" };
		d.box(fx, EDGE, side, 290, c.block);
		d.text(t("mock.fx"), fx + side / 2, 58, 20, { ...middle, colour: c.dim });
		d.text(t("mock.echo"), fx + side / 2, 112, 34, { ...middle, weight: 800 });
		d.box(fx + side / 2 - 32, 148, 64, 4, c.empty, 2);
		d.text("128.0", fx + side / 2, 200, 40, { ...middle, weight: 800 });
		d.text(t("mock.beat"), fx + side / 2, 248, 20, {
			...middle,
			colour: c.dim,
		});
		view.tabs.labels.forEach((label, index) =>
			d.chip(...tabRect(index, side), label, {
				on: Boolean(label) && view.tabs.on === label,
				size: side > 200 ? 22 : 16,
				radius: ROUND,
				ink: view.tabs.on === label ? undefined : c.dim,
			})
		);

		view.strip();
		if (!view.decks) return;

		[0, 1].forEach((deck) => {
			const x = deckX(deck);
			d.box(x, 632, STRIP.w, 152, c.block);
			d.dot(x + 54, 708, 32, c.raised);
			d.text(String(deck + 1), x + 54, 708, 34, { ...middle, weight: 800 });
			d.text(deck ? "01:07" : "04:20", x + 106, 676, 42, { weight: 800 });
			d.text("128.0", x + 596, 676, 32, { align: "right", colour: c.dim });
			d.wave(x + 106, 712, 490, 52, {
				perBeat: 11,
				seed: deck * 17 + 3,
				stride: 8,
				head: deck ? 360 : 90,
			});
		});
	}

	/** Le due file di pad di ogni deck, quando nessun pannello è aperto. */
	function cueStrip(c, d, cell) {
		[0, 1].forEach((deck) => {
			d.box(deckX(deck), STRIP.y, STRIP.w, STRIP.h, c.block);
			for (let i = 0; i < 8; i++)
				cell(
					i,
					deckX(deck) + 14 + (i % 4) * 149,
					STRIP.y + 14 + Math.floor(i / 4) * 58,
					143,
					50,
					deck
				);
		});
	}

	function emptyCue(c, d) {
		return (i, x, y, w, h) =>
			d.chip(x, y, w, h, String.fromCharCode(65 + i), {
				size: 22,
				radius: 8,
				ink: c.dim,
			});
	}

	// --- logo e campioni: anteprime ferme ---------------------------------------

	let logo = null;
	let theme = "dark";
	let pads = [];
	let chosen = 0;
	let playing = [];

	/** Dove sta il logo nello schermo: 864×386 al massimo, al centro delle onde. */
	function logoBounds(width, height) {
		const scale = Math.min(1, 864 / width, 386 / height);
		return {
			x: 640 - (width * scale) / 2,
			y: 244 - (height * scale) / 2,
			scale,
		};
	}

	function drawLogo(p, c, d) {
		if (!logo) {
			d.text(t("mock.logo"), 640, 244, 60, {
				align: "center",
				weight: 800,
				colour: c.dim,
			});
			return;
		}
		const ratio = window.devicePixelRatio || 1;
		const width = logo.width / ratio;
		const height = logo.height / ratio;
		const { x, y, scale } = logoBounds(width, height);
		p.drawImage(logo, x, y, width * scale, height * scale);
	}

	function drawStill(canvas) {
		const sampler = canvas.dataset.preview === "samples";
		const p = surface(canvas, SCREEN);
		const c = palette(canvas, !sampler && theme === "light");
		const d = pen(p, c);
		const cue = emptyCue(c, d);
		d.screen(SCREEN, () =>
			mainScreen(p, c, d, {
				side: SIDE.still,
				decks: true,
				tabs: {
					labels: ["KEY", "STEMS", sampler ? "SAMPLES" : "STATUS", "BEAT FX"],
					on: sampler ? "SAMPLES" : "STATUS",
				},
				centre: sampler ? null : () => drawLogo(p, c, d),
				strip: () =>
					cueStrip(c, d, (i, x, y, w, h, deck) => {
						if (!sampler) return cue(i, x, y, w, h);
						const colour = pads[i]?.colour;
						const active = playing.includes(i);
						const label = String(i + 1);
						if (!colour)
							d.chip(x, y, w, h, label, { size: 22, radius: 8, ink: c.dim });
						else
							d.chip(x, y, w, h, label, {
								size: 22,
								radius: 8,
								fill: active ? colour : mix(colour, 0.28),
							});
						if (colour && chosen === i && !deck)
							d.ring(x + 2, y + 2, w - 4, h - 4, colour, 7, 3);
					}),
			})
		);
	}

	function drawStills() {
		for (const canvas of document.querySelectorAll("canvas.rx3-mock")) {
			keepSharp(canvas, () => drawStill(canvas));
			drawStill(canvas);
		}
	}

	// --- tutorial animati ---------------------------------------------------------

	function stopPadAccess(canvas) {
		if (canvas.accessFrame) cancelAnimationFrame(canvas.accessFrame);
		canvas.accessFrame = null;
	}

	/** Il primo fotogramma può portare un'ora appena precedente all'avvio. */
	const since = (start, now) => Math.max(0, now - start);

	/** Tempo del tutorial: scorre da solo, oppure è fermo dove l'ha lasciato il clic. */
	function guideElapsed(canvas, now, start, still) {
		const { manualStep, manualTime, startTime, startStep } = canvas.dataset;
		let elapsed;
		if (manualStep !== undefined)
			elapsed =
				manualTime !== undefined
					? Number(manualTime)
					: Number(manualStep) * STEP_MS + 3300;
		else if (still) elapsed = 0;
		else
			elapsed =
				Number(startTime || Number(startStep || 0) * STEP_MS) +
				since(start, now);
		canvas.dataset.elapsed = String(elapsed);
		return elapsed;
	}

	const TEXTS = {
		keyshift: "keyShiftAccess",
		"key-sync": "keySyncAccess",
		stems: "stemAccess",
		samples: "sampleAccess",
	};

	/** Un clic su un passaggio: l'animazione riparte da lì. */
	function goToStep(canvas, step) {
		delete canvas.dataset.manualTime;
		if (reducedMotion.matches) {
			canvas.dataset.manualStep = String(step);
		} else {
			delete canvas.dataset.manualStep;
			canvas.dataset.startTime = String(step * STEP_MS);
		}
		canvas.refreshGuide();
	}

	/**
	 * L'elenco dei passaggi accanto all'animazione, al posto della didascalia
	 * del toolkit che ne mostra uno per volta.
	 */
	function showSteps(canvas, step, phase) {
		if (!canvas.steps) {
			const player = canvas.closest(".guide-player");
			const stage = document.createElement("div");
			stage.className = "guide-stage";
			canvas.steps = document.createElement("ol");
			canvas.steps.className = "guide-steps";
			for (let n = 0; n < STEPS; n++) {
				const item = document.createElement("li");
				const button = document.createElement("button");
				const number = document.createElement("span");
				button.type = "button";
				number.className = "guide-number";
				number.textContent = String(n + 1);
				button.append(number, document.createElement("span"));
				button.addEventListener("click", () => goToStep(canvas, n));
				item.append(button);
				canvas.steps.append(item);
			}
			player.before(stage);
			stage.append(player, canvas.steps);
		}
		const { access, view, layout } = canvas.dataset;
		const kind =
			view === "touch"
				? "touchStep"
				: layout === "echo"
					? "echoStep"
					: "padStep";
		[...canvas.steps.querySelectorAll("button")].forEach((button, n) => {
			const text = t(`${TEXTS[access]}.${kind}${n}`);
			if (button.lastChild.textContent !== text)
				button.lastChild.textContent = text;
			if (n === step) button.setAttribute("aria-current", "step");
			else button.removeAttribute("aria-current");
			button.style.setProperty("--phase", n === step ? phase.toFixed(3) : 0);
		});
	}

	function renderPadAccess(canvas, kind) {
		stopPadAccess(canvas);
		const physical = kind === "stems" && canvas.dataset.view !== "touch";
		const height = physical ? 508 : kind === "samples" ? 916 : GUIDE;
		const drawView = physical ? drawPads : drawTouch;
		const still = reducedMotion.matches && canvas.dataset.autoplay !== "true";
		const start = performance.now();
		const c = palette(canvas);
		let last = -Infinity;

		function paint(now) {
			const elapsed = guideElapsed(canvas, now, start, still);
			const step = Math.floor(elapsed / STEP_MS) % STEPS;
			const phase = (elapsed % STEP_MS) / STEP_MS;
			canvas.dataset.step = String(step);
			canvas.updateGuideCaption?.(step);
			showSteps(canvas, step, phase);
			const p = surface(canvas, height);
			const d = pen(p, c);
			d.screen(height, () =>
				drawView(canvas, { p, c, d, kind, step, phase, elapsed, height })
			);
		}
		function frame(now) {
			const details = canvas.closest("details");
			if (!canvas.isConnected || canvas.closest("[hidden]") || !details?.open)
				return stopPadAccess(canvas);
			if (now - last >= FRAME_MS) {
				last = now;
				paint(now);
			}
			if (!still && canvas.dataset.manualStep === undefined)
				canvas.accessFrame = requestAnimationFrame(frame);
		}
		keepSharp(canvas, () => {
			if (!canvas.accessFrame && canvas.closest("details")?.open)
				paint(performance.now());
		});
		frame(start);
	}

	/** I pad della console, con i pulsanti che ne scelgono la modalità. */
	function drawPads(canvas, { p, c, d, step, phase, elapsed }) {
		const touched = phase >= TOUCH;
		const finger = !touched;
		const echo = canvas.dataset.layout === "echo";
		const open =
			(step === 1 && touched) ||
			step === 2 ||
			step === 3 ||
			(step === 4 && !touched);
		const cut = (step === 2 && touched) || (step === 3 && !touched);

		const modes = ["HOT CUE", "BEAT LOOP", "SLIP LOOP", "BEAT JUMP"];
		const mode = (i) => [220 + i * 264, 22, 252, 64];
		const shift = [22, 22, 174, 64];
		d.chip(...shift, "SHIFT", {
			on: step === 1 && touched,
			ink: step === 1 && touched ? undefined : c.dim,
		});
		modes.forEach((label, i) => {
			const on = i === (open ? 2 : 0);
			d.chip(...mode(i), label, { on, ink: on ? undefined : c.dim });
		});

		const pad = (i) => [
			22 + (i % 4) * 312,
			108 + Math.floor(i / 4) * 194,
			300,
			182,
		];
		for (let i = 0; i < 8; i++) {
			const [x, y, w, h] = pad(i);
			const centre = { align: "center", weight: 800 };
			if (!open) {
				const colour = i < 4 ? HOT_CUES[i] : null;
				d.box(x, y, w, h, colour ? mix(colour, 0.24) : c.block);
				d.text(String.fromCharCode(65 + i), x + w / 2, y + h / 2, 42, {
					...centre,
					colour: colour || c.dim,
				});
				continue;
			}
			const echoPad = echo && i >= 4 && i < 7;
			const role = echoPad ? i - 4 : i < 3 ? i : -1;
			if (role < 0) {
				d.box(x, y, w, h, c.block);
				continue;
			}
			const colour = c.stems[role];
			const off = role === 0 && cut && !echoPad;
			d.box(x, y, w, h, off ? c.raised : echoPad ? mix(colour, 0.24) : colour);
			const ink = off ? c.dim : echoPad ? colour : "#ffffff";
			d.text(["VOCAL", "INST", "DRUMS"][role], x + w / 2, y + 78, 36, {
				...centre,
				colour: ink,
			});
			d.text(
				echoPad ? `ECHO · ${i + 1}` : String(i + 1),
				x + w / 2,
				y + 122,
				24,
				{ align: "center", colour: ink }
			);
			// l'ultimo beat della voce si ripete quattro volte, sempre più piano
			if (echoPad && role === 0 && step === 2 && touched)
				[1, 0.65, 0.4, 0.2].forEach((level, n) => {
					if (phase >= TOUCH + 0.1 * (n + 1))
						d.dot(x + 28 + n * 26, y + 30, 8, mix("#ffffff", level));
				});
		}

		const options = { time: elapsed, finger };
		const square = { ...options, radius: ROUND };
		if (step === 1) {
			d.tap(...shift, options);
			d.tap(...mode(2), options);
		}
		if (step === 2) d.tap(...pad(echo ? 4 : 0), square);
		if (step === 3) d.tap(...pad(0), square);
		if (step === 4) d.tap(...mode(0), options);
		p.globalAlpha = 1;
	}

	/** Lo schermo touch: si apre un pannello, si usa, si richiude. */
	function drawTouch(canvas, state) {
		const { p, c, d, kind, step, phase, elapsed, height } = state;
		const key = kind === "keyshift" || kind === "key-sync";
		const stems = kind === "stems";
		const samples = !key && !stems;
		const tab = (name, own) =>
			canvas.dataset[name] === "1" ||
			(canvas.dataset[name] === undefined && own);
		const keyTab = tab("keyTab", key);
		const stemsTab = tab("stemsTab", stems);
		const samplesTab = tab("samplesTab", samples);

		const touched = phase >= TOUCH;
		const opened = (step > 0 && step < 4) || (step === 4 && !touched);
		const own = key ? "KEY" : stems ? "STEMS" : "SAMPLES";
		const none = !keyTab && !stemsTab;
		const labels = [
			keyTab ? "KEY" : none ? "ZOOM" : "",
			stemsTab ? "STEMS" : none ? "GRID" : "",
			samplesTab ? "SAMPLES" : "STATUS",
			"BEAT FX",
		];
		const cut =
			stems && ((step === 2 && touched) || (step === 3 && phase < 0.1));
		const drag = Math.min(1, Math.max(0, (phase - 0.2) / 0.6));
		const eased = 1 - Math.pow(1 - drag, 3);

		mainScreen(p, c, d, {
			side: SIDE.guide,
			beat: elapsed * BEATS_PER_MS * 0.35,
			tint: cut ? c.stems[1] : undefined,
			tabs: {
				labels,
				on: opened ? own : samplesTab ? "" : "STATUS",
			},
			strip() {
				if (!opened) cueStrip(c, d, emptyCue(c, d));
				else if (key) keyStrip(canvas, state);
				else if (stems) stemStrip(state, cut, eased);
				else volumeStrip(state, eased);
			},
		});
		if (samples) samplePads(state, opened);

		// in primo piano resta solo ciò di cui parla il passaggio
		const ownTab = [...tabRect(labels.indexOf(own), SIDE.guide), ROUND];
		const panel = (deck) => [deckX(deck), STRIP.y, STRIP.w, STRIP.h];
		const strip = [EDGE, STRIP.y, WIDTH - EDGE * 2, STRIP.h];
		const below = [
			EDGE,
			GUIDE - 4,
			WIDTH - EDGE * 2,
			height - GUIDE - EDGE + 4,
		];
		const lane = [LANE.x, laneY(0), laneWidth(SIDE.guide), LANE.h];
		const zones = [
			[ownTab],
			[ownTab, ...(samples ? [strip, below] : [panel(0), panel(1)])],
			samples ? [below] : key ? [panel(1)] : [panel(0), lane],
			samples ? [strip] : key ? [panel(1)] : [panel(0), lane],
			[ownTab],
		];
		d.focus(height, zones[step]);

		const hold = { time: elapsed, finger: !touched };
		if (step === 0 || step === 4)
			d.tap(...ownTab.slice(0, 4), {
				time: elapsed,
				radius: ROUND,
				finger: step === 0 || !touched,
			});
		const target = state.targets?.[step];
		if (target) d.tap(...target.rect, { ...hold, ...target });
	}

	/** Dove si tocca in un passaggio: si disegna sopra a tutto il resto. */
	function aim(state, step, rect, options) {
		state.targets = { ...state.targets, [step]: { rect, ...options } };
	}

	function stemStrip(state, cut, eased) {
		const { c, d, step } = state;
		[0, 1].forEach((deck) => {
			d.box(deckX(deck), STRIP.y, STRIP.w, STRIP.h, c.block);
			STEMS.forEach((name, i) => {
				const w = 190;
				const h = 52;
				const x = deckX(deck) + 14 + i * 200;
				const y = STRIP.y + 14;
				const first = deck === 0 && i === 0;
				const off = first && cut;
				const level = first && step === 3 && !cut ? 1 - 0.31 * eased : 1;
				const amount = level < 1 ? ` ${Math.round(level * 100)}%` : "";
				const colour = c.stems[i];
				d.box(x, y, w, h, off ? c.raised : mix(colour, 0.28), 8);
				if (!off) d.box(x, y, w * level, h, colour, 8);
				d.text(name.toUpperCase() + amount, x + w / 2, y + h / 2, 22, {
					align: "center",
					colour: off ? c.dim : "#ffffff",
				});
				d.wave(x, y + 64, w, 44, {
					perBeat: 30,
					seed: i * 11 + deck + 5,
					tint: off ? "#5e5e5e" : colour,
					level,
					stride: 8,
				});
				if (!first) return;
				aim(state, 2, [x, y, w, h], { radius: 8 });
				aim(state, 3, [x, y, w, h], {
					radius: 8,
					finger: true,
					at: x + 10 + (w - 20) * level,
					drop: 20,
				});
			});
		});
	}

	function volumeStrip(state, eased) {
		const { c, d, step } = state;
		const value = step === 3 ? Math.round(50 + 25 * eased) : 50;
		const y = STRIP.y + STRIP.h / 2;
		const x = 130;
		const w = 990;
		const at = x + (w * value) / 100;
		d.box(EDGE, STRIP.y, WIDTH - EDGE * 2, STRIP.h, c.block);
		d.text("VOL", 48, y, 24, { colour: c.dim });
		d.box(x, y - 5, w, 10, c.empty, 5);
		d.box(x, y - 5, at - x, 10, c.tap, 5);
		d.dot(at, y, 16, "#ffffff");
		d.text(String(value), 1232, y, 36, { align: "right", weight: 800 });
		aim(state, 3, [at - 20, y - 20, 40, 40], {
			finger: true,
			at: at + 2,
			drop: 10,
		});
	}

	function samplePads(state, opened) {
		const { c, d, step, phase } = state;
		d.text(t("sampleAccess.physicalPads"), EDGE + 4, 656, 22, {
			colour: c.dim,
		});
		d.text(opened ? "SAMPLES" : "HOT CUE", WIDTH - EDGE - 4, 656, 22, {
			align: "right",
			colour: opened ? c.text : c.dim,
		});
		for (let i = 0; i < 8; i++) {
			const w = 303;
			const h = 102;
			const x = EDGE + (i % 4) * (w + GAP);
			const y = 684 + Math.floor(i / 4) * (h + GAP);
			const colour = opened ? HOT_CUES[i] : null;
			const sounding =
				opened && i === 0 && step === 2 && phase >= TOUCH && phase < 0.9;
			d.box(
				x,
				y,
				w,
				h,
				sounding ? colour : colour ? mix(colour, 0.24) : c.block
			);
			d.text(
				opened
					? t("sampleAccess.sample", { number: i + 1 })
					: String.fromCharCode(65 + i),
				x + w / 2,
				y + h / 2,
				opened ? 26 : 30,
				{
					align: "center",
					colour: sounding ? "#ffffff" : colour || c.dim,
				}
			);
			if (i === 0) aim(state, 2, [x, y, w, h], { radius: ROUND });
		}
	}

	/** Un semitono in più sono 14 posti avanti nell'ordine Camelot. */
	const shifted = (index, by) => (index + 14 * by + 336) % 24;
	const signed = (by) => (by > 0 ? `+${by}` : `−${Math.abs(by)}`);

	function keyStrip(canvas, state) {
		const { c, d, kind, step, phase } = state;
		const sync = kind === "key-sync";
		const proposed = canvas.keyPreview?.shift || 0;
		const touched = phase >= TOUCH;
		let shift = 0;
		if (sync) shift = step > 2 || (step === 2 && touched) ? proposed : 0;
		else shift = (step === 2 && touched) || (step === 3 && !touched) ? 1 : 0;

		const y = STRIP.y + 16;
		const h = 56;
		const low = y + 82;
		/** la tonalità a cui porta un pulsante, scritta sotto */
		const under = (x, w, index) =>
			d.text(KEYS[index], x + w / 2, low, 24, {
				align: "center",
				colour: keyColour(index),
			});

		[0, 1].forEach((deck) => {
			const by = deck ? shift : 0;
			const synced = sync && deck === 1;
			const base = synced ? E_FLAT_MINOR : A_MINOR;
			const index = shifted(base, by);
			const end = synced ? 78 : 124;
			const centre = synced ? 186 : 318;
			const left = deckX(deck) + 14;
			const cx = left + end + GAP;
			const plus = cx + centre + GAP;
			d.box(deckX(deck), STRIP.y, STRIP.w, STRIP.h, c.block);
			d.chip(left, y, end, h, signed(-1), { size: 26 });
			under(left, end, shifted(index, -1));
			d.chip(plus, y, end, h, signed(1), { size: 26 });
			under(plus, end, shifted(index, 1));
			d.key(
				cx,
				y,
				centre,
				h,
				index,
				KEYS[index] + (by ? ` (${signed(by)})` : "")
			);

			// lo spostamento, da −12 a +12 semitoni
			const pitch = (centre - 28) / 24;
			const middle = cx + centre / 2;
			d.box(cx, low - 3, centre, 6, c.empty, 3);
			if (by)
				d.box(
					middle + Math.min(0, by * pitch),
					low - 3,
					Math.abs(by * pitch),
					6,
					c.tap,
					3
				);
			d.dot(middle + by * pitch, low, 10, "#ffffff");

			if (synced) {
				const x = plus + end + GAP;
				const w = deckX(deck) + STRIP.w - 14 - x;
				const target = shifted(base, proposed);
				if (proposed && !shift) {
					d.chip(x, y, w, h, `KEY SYNC ${signed(proposed)}`, { size: 22 });
					under(x, w, target);
					aim(state, 2, [x, y, w, h]);
				} else {
					const status = !shift
						? t("keySyncAccess.unavailable")
						: canvas.dataset.syncMode === "harmonic"
							? "KEY MATCH"
							: "SAME KEY";
					d.text(status, x + w / 2, y + h / 2, 22, {
						align: "center",
						colour: shift ? c.tap : c.dim,
						max: w,
					});
				}
			}
			if (!sync && deck) {
				aim(state, 2, [plus, y, end, h]);
				aim(state, 3, [cx, y, centre, h], { radius: 8 });
			}
		});
	}

	// --- BROWSE con gli abbinamenti di tonalità ------------------------------------

	function stopBrowser(canvas) {
		if (canvas.browserFrame) cancelAnimationFrame(canvas.browserFrame);
		canvas.browserFrame = null;
		canvas.renderGeneration = (canvas.renderGeneration || 0) + 1;
	}

	const LIST = { rows: 8, top: 60, h: 62 };
	const LIST_END = LIST.top + LIST.rows * LIST.h;
	const BROWSER = LIST_END + 12 + 104 + EDGE;
	const RULE_MS = 3200;

	async function renderBrowser(canvas, data) {
		stopBrowser(canvas);
		const generation = canvas.renderGeneration;
		const c = palette(canvas);
		const rows = data.rows.slice(0, LIST.rows);
		const rules = ["green", "yellow", "orange", "red"].filter((name) =>
			rows.some(({ colour }) => colour === name)
		);
		const master = Math.max(0, KEYS.indexOf(data.master));
		const source = Math.max(0, KEYS.indexOf(data.source));
		const start = performance.now();
		let last = -Infinity;

		/** Una riga come quelle della Libreria. */
		function row(d, p, entry, i, rule, shown) {
			const y = LIST.top + i * LIST.h;
			const middle = y + LIST.h / 2;
			const lit = entry.colour && entry.colour === rule;
			const box = [EDGE, y + 2, WIDTH - EDGE * 2, LIST.h - 4];
			if (i === data.selected) d.box(...box, mix(c.text, 0.1), 8);
			if (lit) {
				p.globalAlpha = 0.2 * shown;
				d.box(...box, c.match[rule], 8);
			}
			p.globalAlpha = lit || !rule ? 1 : 1 - 0.6 * shown;
			d.text(String(i + 1), 50, middle, 22, {
				align: "center",
				weight: 400,
				colour: c.dim,
			});
			d.cover(84, y + 8, 46, i);
			d.bar(150, middle - 11, 170 + ((i * 47) % 150), c.text);
			d.bar(150, middle + 13, 90 + ((i * 29) % 80));
			d.wave(500, y + 14, 240, LIST.h - 28, {
				perBeat: 14,
				seed: i * 7 + 2,
				stride: 8,
				tint: c.dim,
			});
			if (entry.colour) d.match(1116, middle - 18, entry.colour, 1.4);
			d.text(entry.key, 1240, middle, 26, { align: "right" });
			p.globalAlpha = 1;
		}

		function paint(now) {
			const elapsed = since(start, now);
			const rule = rules[Math.floor(elapsed / RULE_MS) % rules.length];
			const phase = (elapsed % RULE_MS) / RULE_MS;
			const shown = reducedMotion.matches
				? 1
				: Math.min(1, phase / 0.08, (1 - phase) / 0.08);
			const p = surface(canvas, BROWSER);
			const d = pen(p, c);
			d.screen(BROWSER, () => {
				const head = { colour: c.dim, weight: 400 };
				d.text("#", 50, 32, 20, { ...head, align: "center" });
				d.text("TRACK", 150, 32, 20, head);
				d.text("PREVIEW", 500, 32, 20, head);
				d.text("KEY", 1240, 32, 20, { ...head, align: "right" });
				rows.forEach((entry, i) => row(d, p, entry, i, rule, shown));

				// il nome dell'abbinamento, sulla prima riga che lo ha
				const first = rows.findIndex(({ colour }) => colour === rule);
				if (first >= 0) {
					const label = t(`keyMatch.match.${rule}`);
					const y = LIST.top + first * LIST.h + 10;
					p.font = `700 22px ${c.font}`;
					const w = p.measureText(label).width + 44;
					p.globalAlpha = shown;
					d.chip(1088 - w, y, w, 42, label, {
						size: 22,
						fill: c.match[rule],
						ink: "#151515",
					});
					p.globalAlpha = 1;
				}

				[0, 1].forEach((deck) => {
					const x = deckX(deck);
					const y = LIST_END + 12;
					d.box(x, y, STRIP.w, 104, c.block);
					d.cover(x + 16, y + 16, 72, deck);
					d.text(t("mock.deck", { number: deck + 1 }), x + 108, y + 36, 22, {
						colour: c.dim,
					});
					d.text(deck ? "01:07" : "04:20", x + 108, y + 72, 32, {
						weight: 800,
					});
					if (!deck)
						d.text("MASTER", x + 470, y + 52, 20, {
							align: "right",
							colour: c.dim,
						});
					const badge = [x + 490, y + 24, 112, 56];
					d.key(...badge, deck ? source : master, undefined, 30);
					if (deck || !rule) return;
					p.globalAlpha = shown;
					d.ring(
						badge[0] - 6,
						badge[1] - 6,
						badge[2] + 12,
						badge[3] + 12,
						c.match[rule],
						14
					);
					p.globalAlpha = 1;
				});
			});
			canvas.dataset.transition = rule ?? "";
		}
		function animate(now) {
			if (
				canvas.renderGeneration !== generation ||
				!canvas.isConnected ||
				canvas.closest("[hidden]")
			) {
				canvas.browserFrame = null;
				return;
			}
			if (now - last >= (reducedMotion.matches ? RULE_MS : FRAME_MS)) {
				last = now;
				paint(now);
			}
			canvas.browserFrame = requestAnimationFrame(animate);
		}
		keepSharp(canvas, () => paint(performance.now()));
		canvas.browserFrame = requestAnimationFrame(animate);
	}

	window.rx3mock = {
		renderPadAccess,
		stopPadAccess,
		renderBrowser,
		stopBrowser,
		logoBounds,
		setLogo(image, mode) {
			logo = image;
			theme = mode;
			drawStills();
		},
		setPads(values, selected, active) {
			pads = values;
			chosen = selected;
			playing = active;
			drawStills();
		},
	};
	window.addEventListener("rx3language", drawStills);
	window.addEventListener("rx3theme", drawStills);
	document.fonts.addEventListener("loadingdone", drawStills);
	drawStills();
})();
