import { execFileSync } from "node:child_process";
import { createRequire } from "node:module";
import path from "node:path";

const require = createRequire(import.meta.url);

/*
 * ffmpeg (dal pacchetto ffmpeg-static, scaricato per il sistema su cui si
 * compila) e il toolkit RX3 vanno fuori dall'archivio asar,
 * in resources/: sono programmi e file esterni che l'app avvia, e un processo
 * esterno non può leggere dentro un asar. main.ts li cerca lì quando l'app
 * è installata (app.isPackaged).
 */
const ffmpegBinary = require("ffmpeg-static");

const product = require("../../product.json");

const NAME = product.name;

export default {
	// le build finiscono in <repo>/release (ignorata da git)
	outDir: "../../release",
	packagerConfig: {
		name: NAME,
		executableName: product.id,
		appBundleId: product.appId,
		appCategoryType: "public.app-category.music",
		appCopyright: `Copyright © 2026 ${product.publisher}`,
		asar: true,
		prune: false,
		ignore: [
			/^\/node_modules/,
			/^\/out/,
			/^\/src/,
			/^\/public/,
			/^\/scripts/,
			/^\/resources/,
			/^\/.gitignore/,
			/^\/forge.config.js/,
			/^\/tsconfig.json/,
			/^\/vitest.config.ts/,
			/^\/CHANGELOG.md/,
			/^\/\.turbo/,
			/\.map$/,
			/^\/build\/installer-sidebar\.bmp/,
		],
		// l'estensione la sceglie il packager: .ico su Windows, .icns su macOS
		icon: "./build/icon",
		extraResource: [
			"./resources/rx3-mods",
			"./resources/rx3-bridge",
			// le licenze viaggiano con il programma
			"../../LICENSE.txt",
			"../../THIRD_PARTY_NOTICES.md",
			ffmpegBinary,
		],
		win32metadata: {
			CompanyName: product.publisher,
			FileDescription: NAME,
			ProductName: NAME,
		},
	},
	rebuildConfig: {},
	hooks: {
		/*
		 * macOS: senza un certificato Apple l'app non è firmata, e su Apple
		 * Silicon un'app scaricata e non firmata non parte proprio. Una firma
		 * "ad hoc" la fa partire (al primo avvio: clic destro → Apri).
		 */
		postPackage: async (_config, { platform, outputPaths }) => {
			if (platform !== "darwin") return;
			for (const out of outputPaths) {
				const app = path.join(out, `${NAME}.app`);
				execFileSync("codesign", ["--force", "--deep", "--sign", "-", app], {
					stdio: "inherit",
				});
			}
		},
	},
	makers: [
		// Windows: l'installer classico (Setup.exe con le finestre Avanti/Fine)
		// lo crea scripts/make-installer.js con NSIS, partendo dall'app impacchettata
		// macOS: l'immagine disco (.dmg) la crea il workflow di release con
		// hdiutil, lo strumento di macOS (il maker-dmg dipende da un modulo
		// nativo che non si compila con Node 24)
		// versione portatile (senza installazione) per tutti i sistemi
		{
			name: "@electron-forge/maker-zip",
			platforms: ["win32", "darwin", "linux"],
			config: {},
		},
		// Linux: pacchetto .deb (Ubuntu, Debian, Mint…)
		{
			name: "@electron-forge/maker-deb",
			platforms: ["linux"],
			config: {
				options: {
					name: product.id,
					productName: NAME,
					genericName: "XDJ-RX3 toolkit",
					description: product.description,
					productDescription:
						"Desktop app for XDJ-RX3 owners: local music library with BPM and key, stem separation, playlists for rekordbox and installation of the XDJ-RX3 mod.",
					maintainer: product.publisher,
					homepage: product.repository,
					section: "sound",
					icon: "./build/icon.png",
					categories: ["Audio", "AudioVideo"],
				},
			},
		},
	],
	plugins: [
		{
			name: "@electron-forge/plugin-auto-unpack-natives",
			config: {},
		},
	],
};
