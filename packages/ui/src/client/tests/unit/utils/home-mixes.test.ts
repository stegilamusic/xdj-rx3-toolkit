import { describe, expect, it } from "vitest";
import { artistMixes, type MixTrack } from "@/utils/home-mixes";

function lib(): MixTrack[] {
	const out: MixTrack[] = [];
	let id = 1;
	const add = (artist: string, genre: string, n: number, bpm: number) => {
		for (let i = 0; i < n; i++)
			out.push({
				id: id++,
				path: `/m/${artist}-${i}.mp3`,
				filename: `${artist}-${i}.mp3`,
				title: `${artist} ${i}`,
				artist,
				genre,
				bpm: bpm + i,
				cover_id: `${artist}-${i % 3}`,
			});
	};
	add("Nova", "House", 12, 90);
	add("Lume", "House", 6, 92);
	add("Onda", "Techno", 10, 95);
	add("Alba", "Jazz", 3, 120);
	return out;
}

describe("artistMixes", () => {
	it("mixes the artist with similar tracks of other artists", () => {
		const mixes = artistMixes(lib(), () => null, 8, "2026-12-19");
		const nova = mixes.find((m) => m.label === "Nova Mix")!;
		expect(nova).toBeTruthy();
		expect(nova.tracks.some((t) => t.artist === "Nova")).toBe(true);
		expect(nova.tracks.some((t) => t.artist !== "Nova")).toBe(true);
		expect(new Set(nova.tracks.map((t) => t.id)).size).toBe(nova.tracks.length);
		expect(nova.artists[0]).toBe("Nova");
	});

	it("uses the artist photo when known", () => {
		const mixes = artistMixes(lib(), (name) =>
			name === "Onda" ? "p.jpg" : null
		);
		expect(mixes.find((m) => m.label === "Onda Mix")?.photo).toBe("p.jpg");
	});

	it("is stable within a day and changes on another day", () => {
		const ids = (day: string) =>
			artistMixes(lib(), () => null, 8, day)[0].tracks.map((t) => t.id);
		expect(ids("2026-12-19")).toEqual(ids("2026-12-19"));
		expect(ids("2026-12-19")).not.toEqual(ids("2026-12-20"));
	});
});
