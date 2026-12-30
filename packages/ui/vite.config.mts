import vue from "@vitejs/plugin-vue";
import { fileURLToPath, URL } from "node:url";
import { defineConfig } from "vite";

// https://vitejs.dev/config/
export default defineConfig({
	// le pagine si aprono da rx3-app://ui/: percorsi relativi, nessun server
	base: "./",
	build: {
		outDir: "dist/public",
		// la pagina gira solo dentro Electron
		target: "chrome138",
	},
	resolve: {
		alias: {
			"@": fileURLToPath(new URL("src/client", import.meta.url)),
		},
	},
	plugins: [vue()],
});
