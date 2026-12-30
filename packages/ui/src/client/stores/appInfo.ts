import { defineStore } from "pinia";

const SIDE_PANEL_MIN_WIDTH = 250;
const SIDE_PANEL_MAX_WIDTH = 500;

/** Etichette che si possono nascondere nell'elenco dei brani: visibili di default. */
export type TagSetting =
	| "showBpmTag"
	| "showKeyTag"
	| "showQualityTag"
	| "showFormatTag";

const clampWidth = (width: number) =>
	Math.min(SIDE_PANEL_MAX_WIDTH, Math.max(SIDE_PANEL_MIN_WIDTH, width));

const isShown = (tag: TagSetting) => localStorage.getItem(tag) !== "false";

export const useAppInfoStore = defineStore("appInfo", {
	state: () => ({
		hasSlimSidebar: localStorage.getItem("slimSidebar") === "true",
		showBpmTag: isShown("showBpmTag"),
		showKeyTag: isShown("showKeyTag"),
		showQualityTag: isShown("showQualityTag"),
		showFormatTag: isShown("showFormatTag"),
		isMobileSidebarOpen: false,
		isStemBarOpen: localStorage.getItem("stemTabOpen") === "true",
		sideBarTabWidth: clampWidth(
			Number(localStorage.getItem("sidePanelWidth")) || 300
		),
	}),
	actions: {
		setSlimSidebar(slim: boolean) {
			this.hasSlimSidebar = slim;
			localStorage.setItem("slimSidebar", String(slim));
		},
		setTag(tag: TagSetting, shown: boolean) {
			this[tag] = shown;
			localStorage.setItem(tag, String(shown));
		},
		toggleMobileSidebar() {
			this.isMobileSidebarOpen = !this.isMobileSidebarOpen;
		},
		closeMobileSidebar() {
			this.isMobileSidebarOpen = false;
		},
		toggleStemBar() {
			this.isStemBarOpen = !this.isStemBarOpen;
			localStorage.setItem("stemTabOpen", String(this.isStemBarOpen));
		},
		setSideBarTabWidth(width: number) {
			this.sideBarTabWidth = clampWidth(width);
			localStorage.setItem("sidePanelWidth", String(this.sideBarTabWidth));
		},
	},
});
