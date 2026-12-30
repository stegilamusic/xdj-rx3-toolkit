import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { LinksUnsupported, syncLinks } from "./missing-stems.js";

let root: string;
let dir: string;
beforeEach(() => {
	root = fs.mkdtempSync(path.join(os.tmpdir(), "missing-stems-"));
	dir = path.join(root, "Missing Stems", "Drums");
});
afterEach(() => {
	vi.restoreAllMocks();
	fs.rmSync(root, { recursive: true, force: true });
});

function track(name: string) {
	const file = path.join(root, "Music", name);
	fs.mkdirSync(path.dirname(file), { recursive: true });
	fs.writeFileSync(file, name);
	return file;
}

describe("cartella Missing Stems", () => {
	it("collega i brani e toglie quelli che hanno gli stems, senza toccare la libreria", async () => {
		const [a, b] = [track("A.flac"), track("B.mp3")];
		await syncLinks(dir, [a, b]);
		expect(fs.readdirSync(dir).sort()).toEqual(["A.flac", "B.mp3"]);
		expect(fs.statSync(a).nlink).toBe(2);

		await syncLinks(dir, [b]);
		expect(fs.readdirSync(dir)).toEqual(["B.mp3"]);
		expect(fs.readFileSync(a, "utf8")).toBe("A.flac");
	});

	it("non cancella mai un file che esiste solo lì", async () => {
		fs.mkdirSync(dir, { recursive: true });
		fs.writeFileSync(path.join(dir, "mio.wav"), "mio");
		fs.writeFileSync(path.join(dir, "note.txt"), "note");
		await syncLinks(dir, [track("A.flac")]);
		await syncLinks(dir, []);
		expect(fs.readdirSync(dir).sort()).toEqual(["mio.wav", "note.txt"]);
	});

	it("se il disco non ha collegamenti si ferma, senza copiare la libreria", async () => {
		vi.spyOn(fs.promises, "link").mockRejectedValue(
			Object.assign(new Error("no"), { code: "EPERM" })
		);
		await expect(syncLinks(dir, [track("A.flac")])).rejects.toThrow(
			LinksUnsupported
		);
		// né cartelle vuote, né file altrui persi
		expect(fs.existsSync(path.dirname(dir))).toBe(false);
		fs.mkdirSync(dir, { recursive: true });
		fs.writeFileSync(path.join(dir, "mio.wav"), "mio");
		await expect(syncLinks(dir, [track("A.flac")])).rejects.toThrow();
		expect(fs.readdirSync(dir)).toEqual(["mio.wav"]);
	});

	it("un brano sparito nel frattempo non ferma gli altri", async () => {
		await syncLinks(dir, [path.join(root, "via.mp3"), track("B.mp3")]);
		expect(fs.readdirSync(dir)).toEqual(["B.mp3"]);
	});
});
