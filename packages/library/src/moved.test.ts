import { join } from "path";
import type { PlaylistRecord, TrackRecord } from "./db.js";
import { adoptMovedTracks } from "./moved.js";

const OLD = join("C:", "Music", "Library");
const NEW = join("N:", "Library");

let nextId = 1;
function track(folder: string, file: string, extra: Partial<TrackRecord> = {}) {
	return {
		id: nextId++,
		path: join(folder, file),
		folder,
		filename: file,
		ext: ".flac",
		size: 1000,
		mtime: 1,
		title: file,
		artist: "",
		album: "",
		genre: "",
		isrc: "",
		codec: "FLAC",
		lossless: 1,
		added_at: 100,
		missing: 0,
		has_cover: 0,
		...extra,
	} as TrackRecord;
}

const gone = async () => false;

describe("adoptMovedTracks", () => {
	test("a library moved to another folder keeps analysis, quality, favorite and playlists", async () => {
		const old = track(OLD, "A - One.flac", {
			added_at: 10,
			bpm_detected: 124,
			key_detected: "8A",
			analysis_version: 3,
			analysis_at: 5,
			quality_score: 90,
			quality_verdict: "ok",
			quality_version: 1,
			quality_at: 6,
			favorite: 1,
			favorite_at: 7,
			favorite_changed_at: 7,
		});
		const moved = track(NEW, "A - One.flac");
		const other = track(OLD, "B.flac");
		const pl: PlaylistRecord = {
			id: 1,
			name: "set",
			paths: [old.path, other.path],
			created_at: 1,
			updated_at: 1,
		};
		const res = await adoptMovedTracks(NEW, [old, moved, other], [pl], gone);
		expect(res.adopted).toBe(1);
		expect(res.removeIds).toEqual([old.id]);
		expect(moved).toMatchObject({
			bpm_detected: 124,
			key_detected: "8A",
			analysis_version: 3,
			quality_score: 90,
			favorite: 1,
			favorite_at: 7,
			added_at: 10,
		});
		expect(pl.paths).toEqual([moved.path, other.path]);
		expect(pl.updated_at).toBeGreaterThan(1);
	});

	test("a copy whose original is still there is not a move", async () => {
		const old = track(OLD, "A.flac", { analysis_version: 3, bpm_detected: 90 });
		const copy = track(NEW, "A.flac");
		const res = await adoptMovedTracks(NEW, [old, copy], [], async () => true);
		expect(res.adopted).toBe(0);
		expect(copy.analysis_version).toBeUndefined();
	});

	test("a different size or name is a different track", async () => {
		const old = track(OLD, "A.flac", { analysis_version: 3 });
		const otherSize = track(NEW, "A.flac", { size: 2000 });
		const otherName = track(NEW, "B.flac");
		const res = await adoptMovedTracks(
			NEW,
			[old, otherSize, otherName],
			[],
			gone
		);
		expect(res.adopted).toBe(0);
	});

	test("data already on the new track is kept", async () => {
		const old = track(OLD, "A.flac", {
			analysis_version: 2,
			bpm_detected: 100,
			quality_version: 1,
			quality_score: 50,
		});
		const moved = track(NEW, "A.flac", {
			analysis_version: 3,
			bpm_detected: 101,
		});
		await adoptMovedTracks(NEW, [old, moved], [], gone);
		expect(moved.bpm_detected).toBe(101);
		expect(moved.analysis_version).toBe(3);
		// la qualità mancava: arriva dal vecchio
		expect(moved.quality_score).toBe(50);
	});

	test("a file moved into a subfolder of the same library", async () => {
		const old = track(NEW, "A.flac", { missing: 1, analysis_version: 3 });
		const moved = track(join(NEW, "Sub"), "A.flac");
		const res = await adoptMovedTracks(NEW, [old, moved], [], gone);
		expect(res.adopted).toBe(1);
		expect(moved.analysis_version).toBe(3);
	});

	test("one old record goes to one new track only", async () => {
		const old = track(OLD, "A.flac", { analysis_version: 3 });
		const n1 = track(NEW, "A.flac");
		const n2 = track(join(NEW, "Copy"), "A.flac");
		const res = await adoptMovedTracks(NEW, [old, n1, n2], [], gone);
		expect(res.adopted).toBe(1);
		expect(n2.analysis_version).toBeUndefined();
	});
});
