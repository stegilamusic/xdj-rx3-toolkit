import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import {
	copyLalalStem,
	findLalalStems,
	parseLalalName,
} from "./lalal-import.js";

let root: string;
beforeEach(() => {
	root = fs.mkdtempSync(path.join(os.tmpdir(), "lalal-import-"));
});
afterEach(() => fs.rmSync(root, { recursive: true, force: true }));

function put(...parts: string[]) {
	const file = path.join(root, ...parts);
	fs.mkdirSync(path.dirname(file), { recursive: true });
	fs.writeFileSync(file, parts.join("/"));
	return file;
}
async function find(keys: string[]) {
	const { stems, unknown } = await findLalalStems(root, keys);
	return { stems: stems.map((s) => `${s.key} [${s.role}]`).sort(), unknown };
}

describe("nomi dei file di LALAL.AI", () => {
	it.each([
		["A - B_vocals_split_by_lalalai", "A - B", "vocals"],
		["A - B_no_vocals_split_by_lalalai", "A - B", "instrumental"],
		["A - B_drum_split_by_lalalai (1)", "A - B", "drums"],
		["A - B (feat. C) (Vocals)", "A - B (feat. C)", "vocals"],
		["A - B (accompaniment)", "A - B", "instrumental"],
	])("%s", (base, name, role) => {
		expect(parseLalalName(base)).toEqual({ name, role });
	});

	it("scarta quello che non serve alla console", () => {
		expect(parseLalalName("A - B_no_drum_split_by_lalalai")).toBeNull();
		expect(parseLalalName("A - B_bass_split_by_lalalai")).toBeNull();
		expect(parseLalalName("A - B (Remix)")).toBeNull();
	});
});

describe("ricerca degli stems", () => {
	it("legge le cartelle per brano e i file sciolti", async () => {
		put("A - B", "A - B_vocals_split_by_lalalai.flac");
		put("A - B", "A - B_no_vocals_split_by_lalalai.flac");
		put("A - B", "A - B_vocals_split_by_lalalai.flac.zpa");
		put("C - D (vocals).wav");
		put("Nessuno - Boh", "Nessuno - Boh_vocals_split_by_lalalai.flac");
		expect(await find(["A - B", "C - D"])).toEqual({
			stems: ["A - B [instrumental]", "A - B [vocals]", "C - D [vocals]"],
			unknown: ["Nessuno - Boh"],
		});
	});

	it("ritrova i brani con apostrofi, numero di traccia e nome tagliato", async () => {
		const long = "Charlie Puth - We Don't Talk Anymore (feat. Selena Gomez)";
		const cut = "Charlie Puth - We Dont Talk Anymore (feat. Selena G";
		put(`${cut}_vocals_split_by_lalalai.flac`);
		put("03 - X - It's", "03 - X - Its_vocals_split_by_lalalai.flac");
		expect(await find([long, "X - It's"])).toEqual({
			stems: [`${long} [vocals]`, "X - It's [vocals]"],
			unknown: [],
		});
	});

	it("tra due brani possibili non sceglie a caso", async () => {
		const cut = "Artista - Un titolo lunghissimo che viene tagliato ";
		put(`${cut}_vocals_split_by_lalalai.flac`);
		const found = await find([`${cut} qui`, `${cut} altrove`]);
		expect(found.stems).toEqual([]);
		expect(found.unknown).toHaveLength(1);
	});
});

it("la seconda importazione non ricopia e non tocca gli stems che ci sono", async () => {
	const file = put("in", "A - B_vocals_split_by_lalalai.flac");
	const dir = path.join(root, "Stems", "A - B");
	const stem = { file, key: "A - B", role: "vocals" as const };
	expect(await copyLalalStem(stem, dir)).toBe(true);
	expect(fs.readdirSync(dir)).toEqual(["A - B [vocals].flac"]);

	fs.writeFileSync(path.join(dir, "A - B [vocals].flac"), "mio");
	expect(await copyLalalStem(stem, dir)).toBe(false);
	expect(fs.readFileSync(path.join(dir, "A - B [vocals].flac"), "utf8")).toBe(
		"mio"
	);
});

it("una copia non riuscita non lascia un file a metà", async () => {
	const dir = path.join(root, "Stems", "A - B");
	const stem = { file: path.join(root, "manca.flac"), key: "A - B" };
	await expect(
		copyLalalStem({ ...stem, role: "vocals" }, dir)
	).rejects.toThrow();
	expect(fs.readdirSync(dir)).toEqual([]);
});
