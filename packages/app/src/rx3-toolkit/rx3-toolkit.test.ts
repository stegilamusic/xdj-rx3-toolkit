import { describe, expect, it } from "vitest";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { fileFilter, injectBridge } from "./page.js";
import { bestPython, readLauncherList, readProbe } from "./python.js";

const resources = path.resolve(import.meta.dirname, "../../resources");
const read = (...parts: string[]) =>
	fs.readFileSync(path.join(resources, ...parts), "utf8");
const json = (...parts: string[]) => JSON.parse(read(...parts));

type Text = string | Record<string, string>;
type Catalog = Record<string, Text>;

/** Tutti i testi inglesi del toolkit: schermate, categorie e moduli. */
function englishTexts(): Catalog {
	const texts: Catalog = {};
	// le scritte dello schermo della console restano in inglese
	for (const [key, text] of Object.entries(
		json("rx3-mods/app/localization/en.json")
	))
		if (!key.startsWith("mock.")) texts[key] = text as Text;
	for (const { id, name, description } of json(
		"rx3-mods/mod/categories.json"
	)) {
		texts[`modules.category.${id}`] = name.en;
		if (description) texts[`modules.category.${id}Hint`] = description.en;
	}
	const modules = path.join(resources, "rx3-mods/mod/modules");
	for (const folder of fs.readdirSync(modules)) {
		const manifest = json("rx3-mods/mod/modules", folder, "manifest.json");
		texts[`module.${manifest.id}.name`] = manifest.name.en;
		texts[`module.${manifest.id}.description`] = manifest.description.en;
		Object.assign(texts, manifest.messages?.en);
	}
	return { ...texts, ...json("rx3-bridge/locales/en.json") };
}

/** Forma di un testo: plurali e parametri, che ogni lingua deve conservare. */
function shape(text: Text) {
	const parameters = (value: string) =>
		[...new Set(value.match(/\{\w+\}/g) ?? [])].sort().join();
	return typeof text === "string"
		? parameters(text)
		: Object.fromEntries(
				Object.entries(text).map(([form, value]) => [form, parameters(value)])
			);
}

const shapes = (catalog: Catalog) =>
	Object.fromEntries(
		Object.entries(catalog)
			.sort(([a], [b]) => (a < b ? -1 : 1))
			.map(([key, text]) => [key, shape(text)])
	);

describe("pagina del toolkit", () => {
	it("riceve i file dell'app nell'ordine giusto", () => {
		const scripts = [
			...injectBridge(read("rx3-mods/app/ui/web/index.html")).matchAll(
				/(?:src|href)="([\w./-]+\.(?:js|css))"/g
			),
		].map((match) => match[1]);
		expect(scripts.slice(0, 5)).toEqual([
			"app.css",
			"bridge/bridge.css",
			"bridge/bridge.js",
			"components.js",
			"bridge/page.js",
		]);
		expect(scripts[5]).toBe("i18n.js");
		expect(scripts.at(-1)).toBe("app.js");
	});

	it("segnala una pagina cambiata invece di aprirla a metà", () => {
		expect(() => injectBridge("<html></html>")).toThrow("è cambiata");
	});

	it("disegna le anteprime con i file dell'app", () => {
		const html = injectBridge(read("rx3-mods/app/ui/web/index.html"));
		expect(html).toContain('src="bridge/preview.js"');
		expect(html).not.toContain("rx3-mock.js");
		// ogni funzione che il toolkit chiama deve esserci
		const web = path.join(resources, "rx3-mods/app/ui/web");
		const called = fs
			.readdirSync(web)
			.filter((file) => file.endsWith(".js") && file !== "rx3-mock.js")
			.flatMap((file) => [
				...read("rx3-mods/app/ui/web", file).matchAll(/rx3mock\.(\w+)/g),
			])
			.map((match) => match[1]);
		const offered = read("rx3-bridge/web/preview.js").split(
			"window.rx3mock = {"
		)[1];
		expect(called.length).toBeGreaterThan(0);
		for (const name of new Set(called))
			expect(offered).toMatch(new RegExp(`^\\t\\t${name}\\b`, "m"));
	});

	it("contiene gli elementi che i file dell'app cercano", () => {
		const html = read("rx3-mods/app/ui/web/index.html");
		for (const id of [
			"rail",
			"tab-settings",
			"connection",
			"samples-stop",
			"drive-path",
			"drive-choose",
			"tasks-dialog",
			"job-close",
		])
			expect(html).toContain(`id="${id}"`);
		expect(html).toContain('data-t="ui.destinationHelp"');
	});

	it("traduce i filtri dei file per Electron", () => {
		expect(fileFilter("Audio (*.wav;*.flac)")).toEqual({
			name: "Audio",
			extensions: ["wav", "flac"],
		});
		expect(fileFilter("Tutti i file (*.*)").extensions).toEqual(["*"]);
	});
});

describe("testi del toolkit", () => {
	const english = englishTexts();

	it("l'italiano è completo, con gli stessi parametri e plurali", () => {
		expect(shapes(json("rx3-bridge/locales/it.json"))).toEqual(shapes(english));
	});

	it("le correzioni al francese riguardano testi esistenti", () => {
		const french: Catalog = json("rx3-bridge/locales/fr.json");
		for (const [key, text] of Object.entries(french))
			expect([key, shape(text)]).toEqual([key, shape(english[key])]);
	});
});

describe("copia di xdj-rx3-mods", () => {
	it("contiene il modulo compilato che dichiara", () => {
		const hook = fs.readFileSync(
			path.join(resources, "rx3-mods/prebuilt/librx3_core.so")
		);
		expect(createHash("sha256").update(hook).digest("hex")).toBe(
			json("rx3-mods/SOURCE.json").hook.sha256
		);
	});

	it("usa le stesse versioni dei pacchetti Python", () => {
		const packages = (text: string) =>
			text
				.split(/\r?\n/)
				.filter((line) => line && !/^(#|ruff)/.test(line))
				// Mac Intel resta indietro con cryptography: non ha versioni più nuove
				.filter((line) => !line.includes('== "darwin"'))
				.map((line) => line.split(";")[0].trim());
		expect(packages(read("rx3-bridge/requirements.txt"))).toEqual(
			packages(read("rx3-mods/requirements.txt"))
		);
	});
});

describe("ricerca di Python", () => {
	const probe = (minor: number, build = "win-amd64", canCreate = true) =>
		JSON.stringify([`C:\\py3${minor}`, [3, minor], build, 8, canCreate]);

	it("accetta solo le versioni con i pacchetti già compilati", () => {
		expect(readProbe(probe(9), "win32")).toBeNull();
		expect(readProbe(probe(10), "win32")?.version).toBe("3.10");
		expect(readProbe(probe(14), "win32")?.version).toBe("3.14");
		expect(readProbe(probe(15), "win32")).toBeNull();
		expect(readProbe("", "win32")).toBeNull();
	});

	it("su Windows scarta il Python di MSYS2", () => {
		const msys = probe(14, "mingw_x86_64_ucrt_gnu");
		expect(readProbe(msys, "win32")).toBeNull();
		expect(readProbe(probe(12, "linux-x86_64"), "linux")).not.toBeNull();
	});

	it("preferisce chi può creare un ambiente, poi il più recente", () => {
		const found = [
			readProbe(probe(14, "linux-x86_64", false), "linux")!,
			readProbe(probe(11, "linux-x86_64"), "linux")!,
			readProbe(probe(12, "linux-x86_64"), "linux")!,
		];
		expect(bestPython(found)?.version).toBe("3.12");
		expect(bestPython([])).toBeNull();
	});

	it("legge l'elenco del programma py", () => {
		const list =
			" -V:3.13 *        C:\\Users\\Nome Cognome\\Python313\\python.exe\r\n" +
			" -V:3.10          C:\\Python310\\python.exe\r\n\r\n";
		expect(readLauncherList(list)).toEqual([
			"C:\\Users\\Nome Cognome\\Python313\\python.exe",
			"C:\\Python310\\python.exe",
		]);
	});
});
