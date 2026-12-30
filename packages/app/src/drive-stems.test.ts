import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import {
	copyStem,
	missingSpace,
	planDrive,
	stemTarget,
	type StemCopy,
} from "./drive-stems.js";

let root: string;
let drive: string;
beforeEach(() => {
	root = fs.mkdtempSync(path.join(os.tmpdir(), "drive-stems-"));
	drive = path.join(root, "USB");
});
afterEach(() => fs.rmSync(root, { recursive: true, force: true }));

function write(file: string, content = "x") {
	fs.mkdirSync(path.dirname(file), { recursive: true });
	fs.writeFileSync(file, content);
	return file;
}
const onDrive = (name: string) =>
	write(path.join(drive, "Contents", "Artista", "Album", name));
/** brani della libreria con il loro .rx3stem pronto, o senza */
function library(names: Record<string, string | null>) {
	const ready = new Map<string, string | null>();
	for (const [name, content] of Object.entries(names))
		ready.set(
			path.join(root, "Musica", name),
			content && write(path.join(root, "pronti", `${name}.rx3stem`), content)
		);
	return {
		tracks: [...ready.keys()],
		prepared: async (track: string) => ready.get(track) ?? null,
	};
}

describe("stems sulla chiavetta", () => {
	it("copia solo gli stems dei brani esportati, con il nome che hanno lì", async () => {
		onDrive("01 - Harbour Lights.flac");
		onDrive("Copper Rain.mp3");
		write(path.join(drive, "Contents", "copertina.jpg"));
		const { tracks, prepared } = library({
			"01 - Harbour Lights.flac": "luci",
			"Copper Rain.mp3": null,
			"Northbound.mp3": "nord",
		});
		const plan = await planDrive(drive, tracks, prepared);
		expect(plan).toMatchObject({ tracks: 2, done: 0 });
		expect(plan.copies.map(({ to }) => path.relative(drive, to))).toEqual([
			path.join("RX3_STEMS", "01 - Harbour Lights.rx3stem"),
		]);

		for (const copy of plan.copies) await copyStem(copy);
		expect(fs.readdirSync(path.join(drive, "RX3_STEMS"))).toEqual([
			"01 - Harbour Lights.rx3stem",
		]);
		expect(await planDrive(drive, tracks, prepared)).toEqual({
			tracks: 2,
			done: 1,
			copies: [],
		});
	});

	it("riconosce i nomi lunghi tagliati da rekordbox, se sono di un brano solo", async () => {
		const long = "Un titolo molto lungo che rekordbox taglia sempre";
		onDrive(`${long.slice(0, 44)}.mp3`);
		const one = library({ [`${long}.mp3`]: "uno" });
		const plan = await planDrive(drive, one.tracks, one.prepared);
		expect(path.basename(plan.copies[0].to)).toBe(
			`${long.slice(0, 44)}.rx3stem`
		);

		const two = library({
			[`${long}.mp3`]: "uno",
			[`${long} (remix).mp3`]: "due",
		});
		expect(await planDrive(drive, two.tracks, two.prepared)).toMatchObject({
			tracks: 1,
			copies: [],
		});
	});

	it("dà a un brano solo il nome che ha, o che avrà, sulla chiavetta", async () => {
		const target = async (name: string) =>
			path.basename(await stemTarget(drive, path.join(root, name)));
		expect(await target("02 - Night Ferry.flac")).toBe(
			"02 - Night Ferry.rx3stem"
		);
		onDrive("02 - NIGHT FERRY.flac");
		expect(await target("02 - Night Ferry.flac")).toBe(
			"02 - NIGHT FERRY.rx3stem"
		);
	});

	it("rifà gli stems cambiati e lascia quelli messi da altri", async () => {
		onDrive("A.mp3");
		onDrive("B.mp3");
		write(path.join(drive, "RX3_STEMS", "A.rx3stem"), "vecchio");
		write(path.join(drive, "RX3_STEMS", "B.rx3stem"), "di un altro");
		const { tracks, prepared } = library({ "A.mp3": "nuovo e più lungo" });
		const plan = await planDrive(drive, tracks, prepared);
		expect(plan.done).toBe(1);
		await copyStem(plan.copies[0]);
		const read = (name: string) =>
			fs.readFileSync(path.join(drive, "RX3_STEMS", name), "utf8");
		expect(read("A.rx3stem")).toBe("nuovo e più lungo");
		expect(read("B.rx3stem")).toBe("di un altro");
	});

	it("dice se lo spazio non basta e non lascia file a metà", async () => {
		fs.mkdirSync(drive);
		const copy = (bytes: number): StemCopy => ({
			from: path.join(root, "manca.rx3stem"),
			to: path.join(drive, "RX3_STEMS", "manca.rx3stem"),
			bytes,
		});
		expect(await missingSpace(drive, [copy(1)])).toBe(0);
		expect(await missingSpace(drive, [copy(2 ** 60)])).toBeGreaterThan(0);
		await expect(copyStem(copy(1))).rejects.toThrow();
		expect(fs.readdirSync(path.join(drive, "RX3_STEMS"))).toEqual([]);
	});

	it("senza un'esportazione di rekordbox non propone niente", async () => {
		const { tracks, prepared } = library({ "A.mp3": "a" });
		expect(await planDrive(drive, tracks, prepared)).toEqual({
			tracks: 0,
			done: 0,
			copies: [],
		});
	});
});
