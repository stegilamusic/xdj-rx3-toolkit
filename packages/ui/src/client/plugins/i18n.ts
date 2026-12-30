import { createI18n } from "vue-i18n";

import { locales } from "@/lang";

/** la lingua scelta; la prima volta quella del sistema, se c'è */
function initialLocale(): "en" | "it" {
	const locale = localStorage.getItem("locale") || navigator.language || "";
	return locale.startsWith("it") ? "it" : "en";
}

export default createI18n({
	legacy: false,
	locale: initialLocale(),
	fallbackLocale: "en",
	messages: locales,
});
