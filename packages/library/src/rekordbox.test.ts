import { mkdtemp, readFile, rm, writeFile } from "fs/promises";
import { tmpdir } from "os";
import { join } from "path";
import {
	buildRekordboxXml,
	exportRekordboxXml,
	rekordboxLocation,
	rekordboxTonality,
} from "./rekordbox.js";

describe("rekordboxLocation", () => {
	test("Windows path with spaces and special characters", () => {
		expect(rekordboxLocation("C:\\Musica\\AC/DC & Co\\Brano #1 è.mp3")).toBe(
			"file://localhost/C:/Musica/AC/DC%20%26%20Co/Brano%20%231%20%C3%A8.mp3"
		);
	});

	test("POSIX path", () => {
		expect(rekordboxLocation("/Users/dj/Music/a b.flac")).toBe(
			"file://localhost/Users/dj/Music/a%20b.flac"
		);
	});
});

describe("rekordboxTonality", () => {
	test.each([
		["8A", "Am"],
		["12a", "Dbm"],
		["8B", "C"],
		["A minor", "Am"],
		["F# min", "F#m"],
		["A♭m", "Abm"],
		["Bbmaj", "Bb"],
		["C", "C"],
		// enarmonie: un solo nome per tonalità, come nella Libreria
		["C#m", "Dbm"],
		["G#m", "Abm"],
		["Gbm", "F#m"],
		["C#", "Db"],
		["A#", "Bb"],
		["", ""],
		[undefined, ""],
		["Open Key 1m", "Open Key 1m"],
	])("%s -> %s", (input, expected) => {
		expect(rekordboxTonality(input)).toBe(expected);
	});
});

describe("buildRekordboxXml", () => {
	const shared = {
		path: "C:\\Music\\Artist - Song.mp3",
		title: 'Song "Club" <Mix> & more',
		artist: "Artist",
		duration: 245.6,
		bpm: 128,
		key: "8A",
		bitrate: 320,
		sample_rate: 44100,
		size: 9_800_000,
		added_at: Date.UTC(2026, 11, 18, 12) / 1000,
	};
	const xml = buildRekordboxXml(
		[
			{ name: "Warm up", tracks: [shared] },
			{
				name: "Peak & Time",
				tracks: [
					{ path: "C:\\Music\\Other.flac" },
					// stesso file, maiuscole diverse: deve restare un solo brano nella collezione
					{ ...shared, path: "c:\\music\\artist - song.MP3" },
				],
			},
		],
		{ name: "RX3 Toolkit", version: "1.0.0" }
	);

	test("collection lists each file once", () => {
		expect(xml).toContain('<COLLECTION Entries="2">');
		expect(xml.match(/<TRACK TrackID=/g)).toHaveLength(2);
	});

	test("track attributes are escaped and complete", () => {
		expect(xml).toContain(
			'<TRACK TrackID="1" Name="Song &quot;Club&quot; &lt;Mix&gt; &amp; more" Artist="Artist" Kind="MP3 File" Size="9800000" TotalTime="246" AverageBpm="128.00" DateAdded="2026-12-18" BitRate="320" SampleRate="44100" Tonality="Am" Location="file://localhost/C:/Music/Artist%20-%20Song.mp3"/>'
		);
	});

	test("track without metadata falls back to the file name", () => {
		expect(xml).toContain(
			'<TRACK TrackID="2" Name="Other" Kind="FLAC File" Location="file://localhost/C:/Music/Other.flac"/>'
		);
	});

	test("playlists reference collection ids in order", () => {
		expect(xml).toContain('<NODE Type="0" Name="ROOT" Count="2">');
		expect(xml).toContain(
			'<NODE Name="Warm up" Type="1" KeyType="0" Entries="1">\r\n        <TRACK Key="1"/>'
		);
		expect(xml).toContain(
			'<NODE Name="Peak &amp; Time" Type="1" KeyType="0" Entries="2">\r\n        <TRACK Key="2"/>\r\n        <TRACK Key="1"/>'
		);
	});

	test("document header", () => {
		expect(xml.startsWith('<?xml version="1.0" encoding="UTF-8"?>')).toBe(true);
		expect(xml).toContain(
			'<PRODUCT Name="RX3 Toolkit" Version="1.0.0" Company=""/>'
		);
	});
});

describe("exportRekordboxXml", () => {
	let dir: string;
	beforeEach(async () => {
		dir = await mkdtemp(join(tmpdir(), "rekordbox-xml-"));
	});
	afterEach(async () => {
		await rm(dir, { recursive: true, force: true });
	});

	test("writes the file and leaves out missing tracks", async () => {
		const present = join(dir, "present.mp3");
		const gone = join(dir, "gone.mp3");
		await writeFile(present, "");
		const file = join(dir, "rekordbox.xml");

		const result = await exportRekordboxXml(
			[{ name: "Set", tracks: [{ path: present }, { path: gone }] }],
			file
		);

		expect(result).toEqual({ file, playlists: 1, tracks: 1, missing: [gone] });
		const xml = await readFile(file, "utf-8");
		expect(xml).toContain('<COLLECTION Entries="1">');
		expect(xml).toContain('Entries="1">');
		expect(xml).not.toContain("gone.mp3");
	});
});
