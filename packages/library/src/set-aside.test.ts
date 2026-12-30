import { mkdir, mkdtemp, readFile, readdir, rm, writeFile } from "fs/promises";
import { tmpdir } from "os";
import { join } from "path";
import { afterEach, beforeEach, expect, it } from "vitest";
import { DUPLICATES_FOLDER, setAsideDuplicates } from "./set-aside.js";

let library: string;

beforeEach(async () => {
	library = await mkdtemp(join(tmpdir(), "rx3-library-"));
});
afterEach(() => rm(library, { recursive: true, force: true }));

it("moves the copies without overwriting files with the same name", async () => {
	await mkdir(join(library, "A"));
	await mkdir(join(library, "B"));
	const first = join(library, "A", "Track.mp3");
	const second = join(library, "B", "Track.mp3");
	await writeFile(first, "first");
	await writeFile(second, "second");

	const result = await setAsideDuplicates(library, [
		{ path: first },
		{ path: second },
	]);

	expect(result).toEqual({ moved: 2, failed: 0 });
	const folder = join(library, DUPLICATES_FOLDER);
	expect((await readdir(folder)).sort()).toEqual([
		"Track (2).mp3",
		"Track.mp3",
	]);
	expect(await readFile(join(folder, "Track (2).mp3"), "utf8")).toBe("second");
});

it("counts the files it cannot move", async () => {
	expect(
		await setAsideDuplicates(library, [{ path: join(library, "gone.mp3") }])
	).toEqual({ moved: 0, failed: 1 });
});
