import { ref, watch, type Ref } from "vue";
import { heroColor } from "@/utils/library-common";

/*
 * Colore dominante di una copertina, per lo sfondo dell'header delle pagine
 *. Si legge l'immagine rimpicciolita su un canvas, si raggruppano
 * i pixel per tinta e si prende il gruppo più "pesante" (saturazione × presenza),
 * poi lo si scurisce quanto basta perché il testo bianco resti leggibile.
 * Se la copertina non è leggibile (CORS, errore) resta il colore ricavato dal nome.
 */

const cache = new Map<string, string | null>();

function rgbToHsl(r: number, g: number, b: number): [number, number, number] {
	r /= 255;
	g /= 255;
	b /= 255;
	const max = Math.max(r, g, b);
	const min = Math.min(r, g, b);
	const l = (max + min) / 2;
	if (max === min) return [0, 0, l];
	const d = max - min;
	const s = l > 0.5 ? d / (2 - max - min) : d / (max + min);
	let h: number;
	if (max === r) h = (g - b) / d + (g < b ? 6 : 0);
	else if (max === g) h = (b - r) / d + 2;
	else h = (r - g) / d + 4;
	return [h * 60, s, l];
}

function loadImage(src: string): Promise<HTMLImageElement> {
	return new Promise((resolve, reject) => {
		const img = new Image();
		img.crossOrigin = "anonymous";
		img.decoding = "async";
		img.onload = () => resolve(img);
		img.onerror = reject;
		img.src = src;
	});
}

export async function extractCoverColor(src: string): Promise<string | null> {
	if (cache.has(src)) return cache.get(src)!;
	let result: string | null = null;
	try {
		const img = await loadImage(src);
		const size = 32;
		const canvas = document.createElement("canvas");
		canvas.width = size;
		canvas.height = size;
		const ctx = canvas.getContext("2d", { willReadFrequently: true });
		if (!ctx) throw new Error("no canvas");
		ctx.drawImage(img, 0, 0, size, size);
		const data = ctx.getImageData(0, 0, size, size).data;

		const buckets = Array.from({ length: 12 }, () => ({
			w: 0,
			r: 0,
			g: 0,
			b: 0,
		}));
		let gr = 0;
		let gg = 0;
		let gb = 0;
		let n = 0;
		for (let i = 0; i < data.length; i += 4) {
			const [r, g, b, a] = [data[i], data[i + 1], data[i + 2], data[i + 3]];
			if (a < 128) continue;
			gr += r;
			gg += g;
			gb += b;
			n++;
			const [h, s, l] = rgbToHsl(r, g, b);
			if (s < 0.2 || l < 0.12 || l > 0.9) continue;
			const w = s * (1 - Math.abs(l - 0.5));
			const bk = buckets[Math.floor(h / 30) % 12];
			bk.w += w;
			bk.r += r * w;
			bk.g += g * w;
			bk.b += b * w;
		}
		if (!n) throw new Error("empty");
		const best = buckets.reduce((a, b) => (b.w > a.w ? b : a));
		const [r, g, b] =
			best.w > n * 0.04
				? [best.r / best.w, best.g / best.w, best.b / best.w]
				: [gr / n, gg / n, gb / n];
		const [h, s, l] = rgbToHsl(r, g, b);
		const sat = Math.min(s, 0.65);
		const light = Math.min(Math.max(l, 0.24), 0.42);
		result = `hsl(${Math.round(h)} ${Math.round(sat * 100)}% ${Math.round(light * 100)}%)`;
	} catch {
		result = null;
	}
	cache.set(src, result);
	return result;
}

/** Colore dell'header: subito quello dal nome, poi quello della copertina appena pronto. */
export function useHeroColor(
	cover: () => string | null | undefined,
	seed: () => string | null | undefined
): Ref<string> {
	const color = ref(heroColor(seed() || ""));
	watch(
		[cover, seed],
		async ([src, name], _old, onCleanup) => {
			let stale = false;
			onCleanup(() => (stale = true));
			const fallback = heroColor(name || "");
			if (!src) {
				color.value = fallback;
				return;
			}
			if (!cache.has(src)) color.value = fallback;
			const c = await extractCoverColor(src);
			if (!stale) color.value = c || fallback;
		},
		{ immediate: true }
	);
	return color;
}
