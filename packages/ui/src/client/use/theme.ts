import { ref, watch } from "vue";

export type ThemeMode = "light" | "dark";

const MODE_KEY = "rx3-mode";
const ACCENT_KEY = "rx3-accentColor";
const DEFAULT_ACCENT = "#1DB954";

function clamp(n: number, min: number, max: number): number {
	return Math.min(max, Math.max(min, n));
}

function hexToRgb(hex: string): [number, number, number] {
	const m = hex.replace("#", "");
	const n = parseInt(
		m.length === 3
			? m
					.split("")
					.map((c) => c + c)
					.join("")
			: m,
		16
	);
	return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
}

function rgbToHex(r: number, g: number, b: number): string {
	const h = (n: number) =>
		clamp(Math.round(n), 0, 255).toString(16).padStart(2, "0");
	return `#${h(r)}${h(g)}${h(b)}`;
}

/** Luminanza relativa (WCAG) per scegliere un testo leggibile sopra un colore. */
function relativeLuminance([r, g, b]: [number, number, number]): number {
	const lin = (c: number) => {
		const v = c / 255;
		return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
	};
	return 0.2126 * lin(r) + 0.7152 * lin(g) + 0.0722 * lin(b);
}

function contrast(l1: number, l2: number): number {
	const [a, b] = l1 > l2 ? [l1, l2] : [l2, l1];
	return (a + 0.05) / (b + 0.05);
}

/** Testo scuro o chiaro: qualunque dia il contrasto migliore sul colore dato. */
export function readableTextColor(hex: string): string {
	const rgb = hexToRgb(hex);
	const lum = relativeLuminance(rgb);
	const dark = contrast(lum, relativeLuminance([20, 20, 20]));
	const light = contrast(lum, relativeLuminance([237, 237, 237]));
	return dark >= light ? "#141414" : "#ededed";
}

function darken(hex: string, amount = 0.18): string {
	const [r, g, b] = hexToRgb(hex);
	return rgbToHex(r * (1 - amount), g * (1 - amount), b * (1 - amount));
}

/** SVG della spunta delle checkbox, nel colore di testo leggibile dato. */
function checkboxCheckDataUri(textColor: string): string {
	const fill = encodeURIComponent(textColor);
	return (
		`url("data:image/svg+xml;charset=utf8,%3Csvg xmlns='http://www.w3.org/2000/svg' ` +
		`height='18' viewBox='3 3 18 18' width='18'%3E%3Cpath fill='${fill}' ` +
		`d='M 10,17 5,12 6.41,10.59 10,14.17 17.59,6.58 19,8 Z'/%3E%3Cpath d='M0 0h24v24H0z' fill='none'/%3E%3C/svg%3E")`
	);
}

/** Applica il colore d'accento (pulsanti, evidenziazioni) su <html>, ovunque nell'app. */
export function applyAccentColor(hex: string) {
	const root = document.documentElement.style;
	const textColor = readableTextColor(hex);
	root.setProperty("--primary-color", hex);
	root.setProperty("--primary-text", textColor);
	root.setProperty("--primary-hover", darken(hex));
	root.setProperty("--checkbox-check", checkboxCheckDataUri(textColor));
}

// l'app è sempre scura: niente più scelta del tema
const mode = ref<ThemeMode>("dark");
localStorage.setItem(MODE_KEY, "dark");
document.documentElement.dataset.theme = "dark";
// colore d'accento fisso: niente più scelta nelle impostazioni
const accentColor = ref(DEFAULT_ACCENT);
localStorage.removeItem(ACCENT_KEY);

// Applica subito il colore d'accento salvato (index.html gestisce già il flash iniziale,
// questo garantisce che resti coerente anche se l'app viene montata senza passare da lì).
applyAccentColor(accentColor.value);

/** Nell'app desktop porta la barra del titolo di sistema nello stesso tema. */
function syncNativeTheme(m: ThemeMode) {
	(window as any).api?.send?.("app:setTheme", m);
}
syncNativeTheme(mode.value);

watch(mode, (newMode, oldMode) => {
	if (oldMode === newMode) return;
	localStorage.setItem(MODE_KEY, newMode);
	document.documentElement.dataset.theme = newMode;
	syncNativeTheme(newMode);
	animateAllElements();
});

watch(accentColor, (hex, old) => {
	if (hex === old) return;
	localStorage.setItem(ACCENT_KEY, hex);
	applyAccentColor(hex);
	animateAllElements();
});

function animateAllElements() {
	// Animating everything to have a smoother theme switch
	const allElements = document.querySelectorAll("*");

	allElements.forEach((el) => {
		el.classList.add("changing-theme");
	});

	document.documentElement.addEventListener(
		"transitionend",
		function transitionHandler() {
			allElements.forEach((el) => {
				el.classList.remove("changing-theme");
			});

			document.documentElement.removeEventListener(
				"transitionend",
				transitionHandler
			);
		}
	);
}

export const useTheme = () => ({
	mode,
	accentColor,
});
