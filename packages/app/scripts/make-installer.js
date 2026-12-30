/*
 * Installer classico per Windows (NSIS): finestre Avanti/Fine, scelta della
 * cartella e di "solo per me / per tutti gli utenti", collegamenti sul
 * desktop e nel menu Start, disinstallatore in "App installate".
 *
 * Parte dall'app già impacchettata da electron-forge (release/RX3
 * Toolkit-win32-x64), quindi va lanciato dopo `electron-forge make`.
 * Il file finisce in release/make/nsis.
 */
import { Arch, build, Platform } from "electron-builder";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const pkg = JSON.parse(
	fs.readFileSync(path.join(root, "package.json"), "utf8")
);
const product = JSON.parse(
	fs.readFileSync(path.join(root, "../../product.json"), "utf8")
);
const NAME = product.name;
const prepackaged = path.resolve(root, "../../release", `${NAME}-win32-x64`);

if (!fs.existsSync(prepackaged)) {
	console.error(`App impacchettata non trovata: ${prepackaged}`);
	console.error("Lancia prima electron-forge make (o package) per Windows.");
	process.exit(1);
}

await build({
	projectDir: root,
	prepackaged,
	targets: Platform.WINDOWS.createTarget(["nsis"], Arch.x64),
	publish: "never",
	config: {
		appId: product.appId,
		productName: NAME,
		copyright: `Copyright © 2026 ${product.publisher}`,
		electronVersion: pkg.devDependencies.electron,
		npmRebuild: false,
		directories: { output: path.resolve(root, "../../release/make/nsis") },
		win: {
			icon: "build/icon.ico",
			executableName: product.id,
			// exe già preparato da electron-forge (icona, versione, nome)
			signAndEditExecutable: false,
		},
		nsis: {
			oneClick: false,
			perMachine: false,
			allowElevation: true,
			allowToChangeInstallationDirectory: true,
			createDesktopShortcut: true,
			createStartMenuShortcut: true,
			shortcutName: NAME,
			uninstallDisplayName: NAME,
			installerIcon: "build/icon.ico",
			uninstallerIcon: "build/icon.ico",
			installerHeaderIcon: "build/icon.ico",
			// immagine a sinistra nelle pagine di benvenuto e di fine
			installerSidebar: "build/installer-sidebar.bmp",
			uninstallerSidebar: "build/installer-sidebar.bmp",
			license: "../../LICENSE.txt",
			runAfterFinish: true,
			// i dati (libreria, impostazioni) restano dopo la disinstallazione
			deleteAppDataOnUninstall: false,
			// lingua dell'installer scelta in base a quella di Windows
			multiLanguageInstaller: true,
			installerLanguages: ["en_US", "it_IT"],
			artifactName: `${NAME.replaceAll(" ", "-")}-\${version}-Setup.\${ext}`,
		},
	},
});

console.log("Installer creato in release/make/nsis");
