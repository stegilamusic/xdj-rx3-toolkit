import {
	artistsOf,
	bpmSimilarity,
	genreFromName,
	keySimilarity,
	suggestTracks,
	topGenres,
	type SuggestTrack,
} from "../../../utils/playlist-suggest";

function tr(path: string, extra: Partial<SuggestTrack> = {}): SuggestTrack {
	return { path, title: path, ...extra };
}

describe("playlist suggestions", () => {
	test("BPM: same tempo, close tempo, double tempo, far tempo", () => {
		expect(bpmSimilarity(128, 128)).toBe(1);
		expect(bpmSimilarity(126, 128)).toBeGreaterThan(0.5);
		expect(bpmSimilarity(64, 128)).toBeCloseTo(0.8);
		expect(bpmSimilarity(100, 128)).toBe(0);
		expect(bpmSimilarity(undefined, 128)).toBe(0);
	});

	test("key: same, compatible on the Camelot wheel, clashing", () => {
		expect(keySimilarity("8A", "8A")).toBe(1);
		expect(keySimilarity("9A", "8A")).toBe(0.8);
		expect(keySimilarity("8B", "8A")).toBe(0.8);
		expect(keySimilarity("3B", "8A")).toBe(0);
	});

	test("splits featured artists", () => {
		expect(artistsOf("Aissa, Kreamly")).toEqual(["aissa", "kreamly"]);
		expect(artistsOf("6ix9ine feat. Anuel AA")).toEqual([
			"6ix9ine",
			"anuel aa",
		]);
		expect(artistsOf("Featherstone")).toEqual(["featherstone"]);
	});

	test("ranks tracks that match the playlist first and skips those already in it", () => {
		const seeds = [
			tr("a", { bpm: 126, _camelot: "8A", genre: "Afro House", artist: "X1" }),
			tr("b", { bpm: 124, _camelot: "9A", genre: "Afro House", artist: "X2" }),
		];
		const library = [
			...seeds,
			tr("far", { bpm: 90, _camelot: "3B", genre: "Pop", artist: "P" }),
			tr("close", {
				bpm: 125,
				_camelot: "8A",
				genre: "Afro House",
				artist: "Q",
			}),
			tr("half", { bpm: 125, _camelot: "3B", genre: "Pop", artist: "R" }),
		];
		const out = suggestTracks(seeds, library);
		expect(out.map((s) => s.track.path)).toEqual(["close", "half", "far"]);
		expect(out[0].reasons).toEqual(
			expect.arrayContaining(["bpm", "key", "genre"])
		);
		expect(out[2].reasons).toEqual([]);
	});

	test("filters by genre and BPM range, also with an empty playlist", () => {
		const library = [
			tr("1", { bpm: 100, genre: "Reggaeton", added_at: 1 }),
			tr("2", { bpm: 126, genre: "Afro House", added_at: 2 }),
			tr("3", { bpm: 140, genre: "Afro House", added_at: 3 }),
		];
		expect(
			suggestTracks([], library, { genre: "Afro House" }).map(
				(s) => s.track.path
			)
		).toEqual(["3", "2"]);
		expect(
			suggestTracks([], library, { bpm: [120, 130] }).map((s) => s.track.path)
		).toEqual(["2"]);
	});

	test("empty playlist: tracks of the genre in its name first", () => {
		const library = [
			tr("pop", { genre: "Pop", added_at: 9 }),
			tr("afro", { genre: "Afro House", added_at: 1 }),
		];
		const out = suggestTracks([], library, {}, 50, "Afro House");
		expect(out.map((s) => s.track.path)).toEqual(["afro", "pop"]);
		expect(out[0].reasons).toEqual(["genre"]);
		expect(suggestTracks([], library).map((s) => s.track.path)).toEqual([
			"pop",
			"afro",
		]);
	});

	test("at most two tracks per artist before the others, the rest at the end", () => {
		const library = [1, 2, 3, 4].map((i) =>
			tr(String(i), { bpm: 120, artist: "Same", added_at: i })
		);
		library.push(tr("other", { bpm: 120, artist: "Other" }));
		const out = suggestTracks([tr("seed", { bpm: 120 })], library);
		expect(out.map((s) => s.track.path)).toEqual(["4", "3", "other", "2", "1"]);
	});

	test("genre from the playlist name and most common genres", () => {
		expect(
			genreFromName("Afro House 2026", ["House", "Afro House", "Pop"])
		).toBe("Afro House");
		expect(genreFromName("Serata", ["Pop"])).toBeNull();
		expect(
			topGenres([
				tr("1", { genre: "Pop" }),
				tr("2", { genre: "Rap" }),
				tr("3", { genre: "Rap" }),
			])
		).toEqual(["Rap", "Pop"]);
	});
});
