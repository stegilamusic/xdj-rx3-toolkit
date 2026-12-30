import {
	createRouter,
	createWebHashHistory,
	type RouteRecordRaw,
} from "vue-router";

import Home from "@/views/HomeView.vue";
import Library from "@/views/LibraryView.vue";

const routes: RouteRecordRaw[] = [
	{ path: "/", name: "Home", component: Home },
	{ path: "/library", name: "Library", component: Library },
	{
		path: "/stems",
		name: "Stems",
		component: () => import("@/views/StemsView.vue"),
	},
	{
		path: "/mod",
		name: "Mod",
		component: () => import("@/views/ModView.vue"),
	},
	{
		path: "/home-mix/:key",
		name: "HomeMix",
		component: () => import("@/views/HomeMixView.vue"),
	},
	{
		path: "/settings",
		name: "Settings",
		component: () => import("@/views/SettingsPage.vue"),
	},
	{
		path: "/info-lalal-api-key",
		name: "LalalApiKey",
		component: () => import("@/views/InfoLalalApiKey.vue"),
	},
	{
		path: "/about",
		name: "About",
		component: () => import("@/views/AboutView.vue"),
	},
	{ path: "/:unknown(.*)*", redirect: "/" },
];

export default createRouter({
	history: createWebHashHistory(),
	routes,
});
