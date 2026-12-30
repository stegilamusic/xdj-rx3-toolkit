import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import ffmpegPath from "ffmpeg-static";
import { describe, expect, it } from "vitest";
import {
	LocalStems,
	type LocalStemsHost,
	type LocalStemsRequest,
} from "./local-stems.js";
import { findPython } from "./python.js";

const flush = () => new Promise((resolve) => setTimeout(resolve));

const track = (id: string): LocalStemsRequest => ({
	id,
	source: `C:/Musica/${id}.mp3`,
	folder: "C:/Stems",
	name: id,
	role: "vocals",
});

/** Un toolkit finto: annota le richieste e aspetta che il test risponda. */
function fakeHost() {
	const calls: string[] = [];
	const setup: unknown[] = [];
	const waiting: ((answer: unknown) => void)[] = [];
	const ask = (name: string) => {
		calls.push(name);
		return new Promise<unknown>((resolve) => waiting.push(resolve));
	};
	const host: LocalStemsHost = {
		probe: async () => ({
			ready: calls.includes("install"),
			device: "cuda",
			light: false,
			megabytes: 3649,
		}),
		prepareToolkit: async () => void (await ask("toolkit")),
		install: () => ask("install"),
		separate: ({ id }) => ask(`separate ${id}`),
		cancel: async () => {
			calls.push("cancel");
			waiting.shift()?.({ ok: true, value: { cancelled: true } });
		},
		release: async () => void calls.push("release"),
		setupProgress: (progress) => setup.push(progress),
	};
	const answer = async (value: unknown = { ok: true, value: {} }) => {
		waiting.shift()!(value);
		await flush();
	};
	return { host, calls, setup, answer };
}

describe("separazione su questo computer", () => {
	it("separa un brano alla volta e alla fine libera la scheda video", async () => {
		const { host, calls, answer } = fakeHost();
		const stems = new LocalStems(host);
		const heard: string[] = [];
		const first = stems.separate(track("uno"), (n) => heard.push(`uno ${n}`));
		const second = stems.separate(track("due"), (n) => heard.push(`due ${n}`));
		expect(stems.separate(track("due"), () => undefined)).toBe(second);
		expect(calls).toEqual(["separate uno"]);

		stems.progress({ percent: 40 });
		await answer();
		expect(await first).toBe(true);
		stems.progress({ percent: 10 });
		expect(heard).toEqual(["uno 40", "due 10"]);
		expect(calls).toEqual(["separate uno", "separate due"]);

		await answer();
		expect(await second).toBe(true);
		expect(calls).toEqual(["separate uno", "separate due", "release"]);
	});

	it("annulla il brano in corso e quelli in attesa", async () => {
		const { host, calls, answer } = fakeHost();
		const stems = new LocalStems(host);
		const [first, second, third] = ["uno", "due", "tre"].map((id) =>
			stems.separate(track(id), () => undefined)
		);
		await stems.cancel("due");
		expect(await second).toBe(false);
		await stems.cancel("uno");
		expect(await first).toBe(false);
		await flush();
		expect(calls).toEqual(["separate uno", "cancel", "separate tre"]);
		await answer();
		expect(await third).toBe(true);
	});

	it("dopo un errore passa al brano seguente", async () => {
		const { host, answer } = fakeHost();
		const stems = new LocalStems(host);
		const first = stems.separate(track("uno"), () => undefined);
		const second = stems.separate(track("due"), () => undefined);
		const failed = expect(first).rejects.toThrow("memoria esaurita");
		await answer({ ok: false, error: "memoria esaurita" });
		await failed;
		await answer();
		expect(await second).toBe(true);
	});

	it("alla chiusura dell'app non parte più niente", async () => {
		const { host, calls, answer } = fakeHost();
		const stems = new LocalStems(host);
		void stems.separate(track("uno"), () => undefined);
		const second = stems.separate(track("due"), () => undefined);
		stems.clear();
		expect(await second).toBe(false);
		await answer({ ok: true, value: { cancelled: true } });
		expect(calls).toEqual(["separate uno", "release"]);
	});

	it("prepara prima il toolkit, poi il motore", async () => {
		const { host, calls, setup, answer } = fakeHost();
		const stems = new LocalStems(host);
		expect(await stems.status()).toMatchObject({
			state: "setup",
			megabytes: 3649,
		});
		const done = stems.prepare();
		expect((await stems.status()).state).toBe("preparing");
		await answer();
		stems.progress({ stage: "torch", megabytes: 100, total: 3649 });
		await answer();
		expect((await done).state).toBe("ready");
		expect(calls).toEqual(["toolkit", "install"]);
		expect(setup).toEqual([
			{ stage: "environment" },
			{ stage: "torch", megabytes: 100, total: 3649 },
		]);
	});

	it("annullata durante il toolkit, non scarica il motore", async () => {
		const { host, calls, answer } = fakeHost();
		const stems = new LocalStems(host);
		const done = stems.prepare();
		await stems.cancelPrepare();
		await answer();
		expect((await done).state).toBe("setup");
		expect(calls).toEqual(["toolkit"]);
	});

	it("senza Python lo dice", async () => {
		const { host } = fakeHost();
		const stems = new LocalStems({ ...host, probe: async () => null });
		expect(await stems.status()).toEqual({ state: "python" });
	});
});

const resources = path.resolve(import.meta.dirname, "../../resources");
const python = await findPython();
const ffmpeg = ffmpegPath as unknown as string | null;

/**
 * local_stems.py con il motore al posto finto: la "voce" è il 40% del brano,
 * abbassata come fa quello vero quando il brano supera il massimo. Tutto il
 * resto (conversioni, livelli, file scritti, annullamento) è quello dell'app.
 */
const SEPARATE = `
import array, json, pathlib, subprocess, sys, threading, types
sys.dont_write_bytecode = True
resources, ffmpeg, temporary = map(pathlib.Path, sys.argv[1:])
sys.path[:0] = [str(resources / "rx3-bridge"), str(resources / "rx3-mods")]
import local_stems
from app.stems import engine, processes, provisioning

runtime = types.SimpleNamespace(ready=True, ffmpeg=str(ffmpeg), models=temporary,
                                separator=None, subprocess_environment=lambda: None)
provisioning.detect = lambda: runtime
local_stems.has_model = lambda model, folder: True
local_stems.models = lambda profile: local_stems.BEST
started = []

FAKE = """
import json, subprocess, sys, time
ffmpeg, source, output, prefix, wait = sys.argv[1:]
for percent in (0, 50, 100):
    print(f" {percent}%|", end="\\\\r", flush=True)
time.sleep(float(wait))
subprocess.run([ffmpeg, "-v", "error", "-i", source, "-af", "volume=0.32", "-c:a", "pcm_f32le", output], check=True)
print("\\\\n" + prefix + json.dumps({"ok": True}), flush=True)
"""

class Engine:
    wait = "0"
    def __init__(self, runtime, config):
        started.append([config["model"], config["options"]["output_single_stem"]])
    def submit(self, source, output):
        return processes.start([sys.executable, "-c", FAKE, str(ffmpeg), str(source),
                                str(output / "stem.wav"), engine.PREFIX, self.wait],
                               stdout=subprocess.PIPE, text=True)
    def outputs(self, folder, roles):
        return {roles[0]: folder / "stem.wav"}
    def close(self):
        pass

engine.AudioSeparatorEngine = Engine

def samples(path):
    raw = subprocess.run([ffmpeg, "-v", "error", "-i", path, "-f", "s16le", "-"],
                         stdout=subprocess.PIPE, check=True).stdout
    return array.array("h", raw)

song = temporary / "brano.wav"
subprocess.run([ffmpeg, "-v", "error", "-f", "lavfi", "-i", "sine=440:d=1:r=44100", "-af",
                "volume=10,pan=stereo|c0=c0|c1=0.5*c0", "-c:a", "pcm_f32le", song], check=True)
separator = local_stems.Separator()

def separate(role, folder):
    seen = []
    task = local_stems.Task(lambda percent: seen.append(percent))
    separator.separate(task, str(song), temporary / folder, "Titolo", role)
    return seen

out = temporary / "out"
progress = separate("vocals", "out")
voice, rest = (samples(out / f"Titolo [{role}].flac") for role in ("vocals", "instrumental"))
kept = (out / "Titolo [instrumental].flac").stat().st_mtime_ns
separate("vocals", "out")
separate("drums", "out")

Engine.wait = "30"
separator.release()
task = local_stems.Task(lambda percent: percent == 95 and threading.Timer(0.2, task.cancel).start())
try:
    separator.separate(task, str(song), temporary / "stopped", "Titolo", "vocals")
    cancelled = False
except processes.Cancelled:
    cancelled = True

print(json.dumps({
    "progress": progress, "files": sorted(path.name for path in out.iterdir()),
    "voice": max(voice), "rest": max(rest),
    "right": max(voice[1::2]), "length": [len(voice), len(rest)],
    "kept": kept == (out / "Titolo [instrumental].flac").stat().st_mtime_ns,
    "started": started, "cancelled": cancelled,
    "stopped": (temporary / "stopped").exists(),
}))
`;

/** pip finto: stampa l'avanzamento, lascia un file provvisorio e fallisce. */
const INSTALL = `
import json, os, pathlib, sys
sys.dont_write_bytecode = True
resources, temporary = map(pathlib.Path, sys.argv[1:])
os.environ["RX3_STEM_STUDIO_HOME"] = str(temporary)
sys.path[:0] = [str(resources / "rx3-bridge"), str(resources / "rx3-mods")]
import local_stems
from app.stems import processes, provisioning

packages = "Lib/site-packages" if sys.platform == "win32" else "lib/python3.12/site-packages"
certifi = temporary / "runtime" / packages / "certifi/cacert.pem"
certifi.parent.mkdir(parents=True)
certifi.write_text("quelli del motore")
bundle = pathlib.Path(provisioning.detect().subprocess_environment()["REQUESTS_CA_BUNDLE"])
before = os.environ.get("TEMP")
(temporary / ".rx3-toolkit-rimasta").mkdir()
seen, commands, inside = [], [], []

def provision(progress, accelerator):
    for label, command in provisioning.install_packages(temporary / "runtime", provisioning.ACCELERATIONS["cuda"]):
        commands.append(command[3:])
        progress(label)
        progress("Progress 5000000 of 10000000")
        processes.run([sys.executable, "-c", "import tempfile; tempfile.mkstemp()"])
        inside.append(sum(1 for _ in temporary.glob(".rx3-toolkit-*/tmp*")))
    raise RuntimeError("rete assente")

provisioning.provision = provision
local_stems.acceleration = lambda: provisioning.ACCELERATIONS["cuda"]
try:
    local_stems.install(local_stems.Task(lambda **fields: seen.append(fields)), sys.executable)
except RuntimeError as error:
    failure = str(error)
print(json.dumps({"seen": seen, "commands": commands, "inside": inside, "failure": failure,
                  "certificates": bundle.read_text(encoding="utf-8")[:17],
                  "left": [path.name for path in temporary.glob(".rx3-toolkit-*")],
                  "restored": os.environ.get("TEMP") == before}))
`;

/** Il motore finto che scarica: come quello vero, la variabile vale più dell'opzione. */
const FETCH = `
import json, os, pathlib, sys, time
sys.dont_write_bytecode = True
resources, temporary = map(pathlib.Path, sys.argv[1:])
os.environ["RX3_STEM_STUDIO_HOME"] = str(temporary)
sys.path[:0] = [str(resources / "rx3-bridge"), str(resources / "rx3-mods")]
import local_stems
from app.stems import processes, provisioning

FAKE = """
import os, pathlib, sys, time
option = next(a.split("=", 1)[1] for a in sys.argv if a.startswith("--model_file_dir="))
folder = pathlib.Path(os.environ.get("AUDIO_SEPARATOR_MODEL_DIR") or option)
name = next(a.split("=", 1)[1] for a in sys.argv if a.startswith("--model_filename="))
(folder / name).write_bytes(bytes(3_000_000))
(folder / "download_checks.json").write_text("{}")
time.sleep(1.2)
"""
run = processes.run
processes.run = lambda command, **options: run([sys.executable, "-c", FAKE, *command[1:]], **options)
seen = []
model = local_stems.BEST["vocals"]
runtime = provisioning.detect()
runtime.models.mkdir(parents=True)
download = local_stems.Download(local_stems.Task(lambda **fields: seen.append(fields["megabytes"])), 913)
download.begin("models", model.megabytes)
local_stems._fetch(download.task, runtime, model, download)
print(json.dumps({"seen": seen, "known": local_stems.has_model(model, runtime.models),
                  "left": sorted(path.name for path in runtime.models.iterdir())}))
`;

describe.skipIf(!python)("local_stems.py: preparazione", () => {
	it("mostra l'avanzamento di un modello e poi lo riconosce", () => {
		const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "rx3-model-"));
		try {
			const result = JSON.parse(
				execFileSync(python!.path, ["-c", FETCH, resources, temporary], {
					encoding: "utf8",
					timeout: 20_000,
				})
			);
			expect(result).toEqual({
				seen: [0, 3],
				known: true,
				left: ["download_checks.json", "vocals_mel_band_roformer.ckpt"],
			});
		} finally {
			fs.rmSync(temporary, { recursive: true, force: true });
		}
	}, 25_000);

	it("mostra i MB e non lascia file provvisori, neanche se fallisce", () => {
		const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "rx3-setup-"));
		try {
			const result = JSON.parse(
				execFileSync(python!.path, ["-c", INSTALL, resources, temporary], {
					encoding: "utf8",
					timeout: 20_000,
				})
			);
			expect(result).toMatchObject({
				failure: "rete assente",
				certificates: "quelli del motore",
				inside: [1, 2, 3],
				left: [],
				restored: true,
			});
			expect(result.seen).toContainEqual({
				stage: "torch",
				megabytes: 5,
				total: 3509,
			});
			const [pip, torch, engine] = result.commands;
			for (const command of [pip, torch, engine])
				expect(command).toContain("--no-cache-dir");
			// PyTorch per la scheda video, e niente che poi lo sostituisca
			for (const name of ["torch==", "torchvision=="]) {
				const pinned = torch.find((item: string) => item.startsWith(name));
				expect(pinned).toBeDefined();
				expect(engine).toContain(pinned);
			}
		} finally {
			fs.rmSync(temporary, { recursive: true, force: true });
		}
	}, 25_000);
});

describe.skipIf(!python || !ffmpeg)("local_stems.py", () => {
	it("scrive voce e strumentale al livello del brano, e si annulla", () => {
		const temporary = fs.mkdtempSync(
			path.join(os.tmpdir(), "rx3-toolkit-stems-")
		);
		try {
			const result = JSON.parse(
				execFileSync(
					python!.path,
					["-c", SEPARATE, resources, ffmpeg!, temporary],
					{ encoding: "utf8", timeout: 25_000 }
				)
			);
			expect(result).toMatchObject({
				progress: [0, 48, 95, 100],
				files: [
					"Titolo [drums].flac",
					"Titolo [instrumental].flac",
					"Titolo [vocals].flac",
				],
				length: [88200, 88200],
				kept: true,
				// lo stesso modello resta caricato per il brano dopo
				started: [
					["vocals_mel_band_roformer.ckpt", "Vocals"],
					["htdemucs_ft.yaml", "Drums"],
					["vocals_mel_band_roformer.ckpt", "Vocals"],
				],
				cancelled: true,
				stopped: false,
			});
			// il brano arriva a 1,25: 0,4 di voce e 0,6 di strumentale
			expect(result.voice / 32768).toBeCloseTo(0.5, 2);
			expect(result.right / 32768).toBeCloseTo(0.25, 2);
			expect(result.rest / 32768).toBeCloseTo(0.75, 2);
		} finally {
			fs.rmSync(temporary, { recursive: true, force: true });
		}
	}, 30_000);
});
