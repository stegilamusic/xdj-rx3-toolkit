/**
 * Adattatore i18n per il motore di "Can I Mix It?" dentro RX3 Toolkit.
 * Sostituisce il modulo originale (che caricava i JSON via fetch):
 * stessi `t(key, params)`, testi in italiano con fallback all'inglese.
 */
import en from "./en.json";
import it from "./it.json";

const dictionaries = { it, en };
let currentLocale = "it";

export function setLocale(locale) {
	currentLocale = locale in dictionaries ? locale : "en";
}

function resolve(obj, key) {
	let cur = obj;
	for (const p of key.split(".")) {
		if (cur == null || typeof cur !== "object") return undefined;
		cur = cur[p];
	}
	return typeof cur === "string" ? cur : undefined;
}

export function t(key, params) {
	let str =
		resolve(dictionaries[currentLocale], key) ?? resolve(en, key) ?? key;
	if (params) {
		for (const [k, v] of Object.entries(params))
			str = str.replaceAll(`{${k}}`, String(v));
	}
	return str;
}
