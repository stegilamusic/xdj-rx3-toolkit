import fs from "fs";
import os from "os";
import { join } from "path";
import { getStemPresence, stemsDirFor } from "./stems.js";

const KEY = "Artista - Titolo";
let stems: string;

beforeEach(() => {
	stems = fs.mkdtempSync(join(os.tmpdir(), "stems-test-"));
});
afterEach(() => fs.rmSync(stems, { recursive: true, force: true }));

/** Aggiunge uno stem senza che la data della cartella cambi, come su exFAT. */
function addStem(role: string) {
	const folder = stemsDirFor(stems, KEY);
	fs.mkdirSync(folder, { recursive: true });
	fs.writeFileSync(join(folder, `${KEY} [${role}].flac`), "");
	const date = new Date("2026-01-01T00:00:00Z");
	fs.utimesSync(folder, date, date);
}

const presence = async () =>
	(await getStemPresence(stems, [{ id: 1, key: KEY }]))[1];

it("finds a stem added while the folder keeps its old date", async () => {
	expect(await presence()).toEqual({
		vocals: false,
		instrumental: false,
		drums: false,
	});
	addStem("vocals");
	expect(await presence()).toEqual({
		vocals: true,
		instrumental: true,
		drums: false,
	});
	addStem("drums");
	expect(await presence()).toEqual({
		vocals: true,
		instrumental: true,
		drums: true,
	});
});

it("notices a stem that was removed", async () => {
	addStem("drums");
	expect((await presence()).drums).toBe(true);
	fs.rmSync(join(stemsDirFor(stems, KEY), `${KEY} [drums].flac`));
	expect((await presence()).drums).toBe(false);
});
