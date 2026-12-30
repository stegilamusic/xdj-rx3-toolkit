import { createApp, watch } from "vue";

import App from "@/App.vue";
import i18n from "@/plugins/i18n";
import router from "@/router";
import { pinia } from "@/stores";
import { useTheme } from "@/use/theme";
import { goBack } from "@/utils/back-nav";

import "@/styles/css/global.css";

import "@/styles/vendor/material-icons.css";
import "@/styles/vendor/OpenSans.css";

const app = createApp(App);

app.use(pinia);
app.use(router);
app.use(i18n);

useTheme();

/* la lingua vale anche per le finestre di sistema, aperte dal processo principale */
watch(
	i18n.global.locale,
	(locale) => {
		localStorage.setItem("locale", locale);
		document.documentElement.lang = locale;
		window.api?.send("app:setLanguage", locale);
	},
	{ immediate: true }
);

app.mount("#app");

/* Alt+← e Alt+→ come nel browser */
document.addEventListener("keyup", (event) => {
	if (!event.altKey) return;
	if (event.key === "ArrowLeft") goBack();
	if (event.key === "ArrowRight") router.forward();
});
