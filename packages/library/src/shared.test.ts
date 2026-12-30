import { join } from "path";
import type { PlaylistRecord, PlaylistTombstone, TrackRecord } from "./db.js";
import {
	emptyShared,
	mergeShared,
	parseShared,
	type LocalLibrary,
	type SharedData,
} from "./shared.js";

// Due PC che vedono la stessa cartella del NAS con percorsi diversi
const LIB1 = join("Z:", "Library");
const LIB2 = join("Y:", "Musica", "Library");

function track(lib: string, file: string, extra: Partial<TrackRecord> = {}) {
	return {
		id: Math.floor(Math.random() * 1e6),
		path: join(lib, file),
		folder: lib,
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
		added_at: 1,
		missing: 0,
		has_cover: 0,
		...extra,
	} as TrackRecord;
}

function pc(
	library: string,
	tracks: TrackRecord[],
	playlists: PlaylistRecord[] = [],
	tombstones: PlaylistTombstone[] = []
): LocalLibrary {
	let nextId = 100;
	let uid = 0;
	return {
		library,
		tracks,
		playlists,
		tombstones,
		newPlaylistId: () => nextId++,
		newUid: () => `uid-${library.length}-${++uid}`,
	};
}

/** Come succede davvero: il file passa per il disco (JSON). */
const roundTrip = (s: SharedData) => parseShared(JSON.stringify(s))!;

describe("mergeShared", () => {
	test("BPM, key, quality, favorite and playlists from one PC reach the other", () => {
		const a1 = track(LIB1, "A - One.flac", {
			bpm_detected: 124,
			key_detected: "8A",
			analysis_version: 3,
			analysis_at: 10,
			quality_score: 87,
			quality_verdict: "ok",
			quality_version: 2,
			quality_at: 11,
			favorite: 1,
			favorite_at: 12,
			favorite_changed_at: 12,
		});
		const pc1 = pc(
			LIB1,
			[a1],
			[
				{
					id: 1,
					name: "reggaeton",
					paths: [a1.path],
					created_at: 5,
					updated_at: 6,
				},
			]
		);
		const shared = emptyShared();
		const r1 = mergeShared(pc1, shared);
		expect(r1.sharedChanged).toBe(true);

		const b1 = track(LIB2, "A - One.flac");
		const pc2 = pc(LIB2, [b1]);
		const r2 = mergeShared(pc2, roundTrip(shared));
		expect(r2.localChanged).toBe(true);
		expect(r2.tracksChanged).toBe(true);
		expect(r2.playlistsChanged).toBe(true);
		expect(b1).toMatchObject({
			bpm_detected: 124,
			key_detected: "8A",
			analysis_version: 3,
			quality_score: 87,
			quality_version: 2,
			favorite: 1,
			favorite_at: 12,
		});
		expect(pc2.playlists).toHaveLength(1);
		expect(pc2.playlists[0]).toMatchObject({
			name: "reggaeton",
			uid: pc1.playlists[0].uid,
			paths: [b1.path],
		});
	});

	test("a second sync with nothing new changes nothing", () => {
		const a1 = track(LIB1, "A - One.flac", {
			analysis_version: 3,
			bpm_detected: 120,
			analysis_at: 1,
		});
		const pc1 = pc(
			LIB1,
			[a1],
			[{ id: 1, name: "x", paths: [a1.path], created_at: 1, updated_at: 1 }]
		);
		let shared = emptyShared();
		mergeShared(pc1, shared);
		shared = roundTrip(shared);
		const again = mergeShared(pc1, shared);
		expect(again.sharedChanged).toBe(false);
		expect(again.localChanged).toBe(false);
	});

	test("the newest change wins: a favorite removed later on PC 2", () => {
		const a1 = track(LIB1, "A.flac", {
			favorite: 1,
			favorite_at: 10,
			favorite_changed_at: 10,
		});
		const pc1 = pc(LIB1, [a1]);
		let shared = emptyShared();
		mergeShared(pc1, shared);

		const b1 = track(LIB2, "A.flac", { favorite: 0, favorite_changed_at: 20 });
		const pc2 = pc(LIB2, [b1]);
		shared = roundTrip(shared);
		expect(mergeShared(pc2, shared).sharedChanged).toBe(true);
		expect(b1.favorite).toBe(0);

		shared = roundTrip(shared);
		mergeShared(pc1, shared);
		expect(a1.favorite).toBe(0);
		expect(a1.favorite_at).toBeUndefined();
	});

	test("an older local value does not overwrite a newer shared one", () => {
		const shared = emptyShared();
		shared.tracks["a.flac"] = {
			size: 1000,
			a: { bpm: 128, key: "9A", v: 3, at: 50 },
		};
		const b1 = track(LIB2, "A.flac", {
			bpm_detected: 127,
			key_detected: "9A",
			analysis_version: 3,
			analysis_at: 40,
		});
		mergeShared(pc(LIB2, [b1]), shared);
		expect(b1.bpm_detected).toBe(128);
		expect(shared.tracks["a.flac"].a!.bpm).toBe(128);
	});

	test("a file that changed size loses its old analysis", () => {
		const shared = emptyShared();
		shared.tracks["a.flac"] = {
			size: 500,
			a: { bpm: 90, v: 3, at: 50 },
			f: { on: 1, since: 5, at: 5 },
		};
		const b1 = track(LIB2, "A.flac", { size: 1000 });
		mergeShared(pc(LIB2, [b1]), shared);
		expect(b1.analysis_version).toBeUndefined();
		expect(shared.tracks["a.flac"].a).toBeUndefined();
		expect(shared.tracks["a.flac"].size).toBe(1000);
		// il preferito resta: è lo stesso brano
		expect(b1.favorite).toBe(1);
	});

	test("a playlist deleted on one PC is deleted on the other", () => {
		const a1 = track(LIB1, "A.flac");
		const pl = {
			id: 1,
			uid: "p1",
			name: "set",
			paths: [a1.path],
			created_at: 1,
			updated_at: 2,
		};
		const pc1 = pc(LIB1, [a1], [pl]);
		let shared = emptyShared();
		mergeShared(pc1, shared);

		const b1 = track(LIB2, "A.flac");
		const pc2 = pc(LIB2, [b1]);
		shared = roundTrip(shared);
		mergeShared(pc2, shared);
		expect(pc2.playlists).toHaveLength(1);

		// eliminata sul PC 1
		pc1.playlists.splice(0, 1);
		pc1.tombstones.push({ uid: "p1", at: 30 });
		shared = roundTrip(shared);
		mergeShared(pc1, shared);
		expect(shared.playlists.p1.deleted).toBe(30);

		shared = roundTrip(shared);
		const r = mergeShared(pc2, shared);
		expect(r.playlistsChanged).toBe(true);
		expect(pc2.playlists).toHaveLength(0);
		// e non torna indietro alla sincronizzazione successiva
		shared = roundTrip(shared);
		expect(mergeShared(pc2, shared).sharedChanged).toBe(false);
	});

	test("a lost write comes back from the PC that still has it", () => {
		const a1 = track(LIB1, "A.flac", {
			favorite: 1,
			favorite_at: 10,
			favorite_changed_at: 10,
		});
		const pc1 = pc(LIB1, [a1]);
		// il file condiviso è stato sovrascritto da un altro PC senza questo dato
		const shared = emptyShared();
		const r = mergeShared(pc1, shared);
		expect(r.sharedChanged).toBe(true);
		expect(shared.tracks["a.flac"].f).toEqual({ on: 1, since: 10, at: 10 });
	});

	test("missing tracks and tracks outside the library are left alone", () => {
		const gone = track(LIB1, "Gone.flac", { missing: 1, favorite: 1 });
		const outside = track(join("C:", "Other"), "B.flac", { favorite: 1 });
		const shared = emptyShared();
		mergeShared(pc(LIB1, [gone, outside]), shared);
		expect(shared.tracks).toEqual({});
	});

	test("an invalid shared file is not treated as empty", () => {
		expect(parseShared("{ not json")).toBeNull();
		expect(parseShared('{"format":2}')).toBeNull();
	});
});
