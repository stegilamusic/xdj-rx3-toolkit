import { execFile, spawn } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";

/** Versioni 3.x per cui esistono già compilati tutti i pacchetti del toolkit. */
const OLDEST = 10;
const NEWEST = 14;

export interface PythonFound {
	path: string;
	version: string;
	minor: number;
	/** su Debian e Ubuntu i moduli per creare un ambiente sono un pacchetto a parte */
	canCreate: boolean;
}

const PROBE = `
import json, struct, sys, sysconfig
try:
    import ensurepip, venv
    create = True
except ImportError:
    create = False
print(json.dumps([sys.executable, list(sys.version_info[:2]), sysconfig.get_platform(), struct.calcsize("P"), create]))
`;

/** I programmi avviati da qui non devono risentire di un altro Python già attivo. */
export function cleanEnv(): NodeJS.ProcessEnv {
	const env = { ...process.env };
	for (const name of ["PYTHONHOME", "PYTHONPATH", "PYTHONUTF8"])
		delete env[name];
	return env;
}

/** Ciò che il programma scrive, o "" se non riesce. */
export function run(file: string, args: string[]): Promise<string> {
	return new Promise((resolve) => {
		execFile(
			file,
			args,
			{
				timeout: 15_000,
				windowsHide: true,
				// "py" non deve scaricare da solo una versione che manca
				env: { ...cleanEnv(), PYTHON_MANAGER_AUTOMATIC_INSTALL: "false" },
			},
			(error, stdout) => resolve(error ? "" : stdout)
		);
	});
}

/** Legge la risposta della prova; null se quel Python non va bene. */
export function readProbe(
	output: string,
	platform: NodeJS.Platform = process.platform
): PythonFound | null {
	let answer: [string, [number, number], string, number, boolean];
	try {
		answer = JSON.parse(output);
	} catch {
		return null;
	}
	const [file, [major, minor], build, pointer, canCreate] = answer;
	if (major !== 3 || minor < OLDEST || minor > NEWEST || pointer !== 8)
		return null;
	// il Python di MSYS2 o Cygwin non può usare i pacchetti compilati per Windows
	if (platform === "win32" && !build.startsWith("win")) return null;
	return { path: file, version: `${major}.${minor}`, minor, canCreate };
}

/** I percorsi elencati da "py -0p", uno per riga. */
export function readLauncherList(output: string): string[] {
	return output
		.split(/\r?\n/)
		.map((line) => /[A-Za-z]:\\.*\.exe/i.exec(line)?.[0])
		.filter((file) => file !== undefined);
}

function installedIn(folder: string | undefined): string[] {
	if (!folder || !fs.existsSync(folder)) return [];
	return fs
		.readdirSync(folder)
		.filter((name) => /^Python3\d+$/i.test(name))
		.map((name) => path.join(folder, name, "python.exe"))
		.filter((file) => fs.existsSync(file));
}

async function candidates(): Promise<string[]> {
	if (process.platform === "win32") {
		const local = process.env.LOCALAPPDATA;
		return [
			...readLauncherList(await run("py", ["-0p"])),
			...installedIn(local && path.join(local, "Programs", "Python")),
			...installedIn(process.env.ProgramFiles),
			"python",
			"python3",
		];
	}
	const names = ["python3"];
	for (let minor = NEWEST; minor >= OLDEST; minor--)
		names.push(`python3.${minor}`);
	// un'app aperta dal Finder non riceve il PATH del terminale
	const found = ["/opt/homebrew/bin", "/usr/local/bin"].flatMap((folder) =>
		names
			.map((name) => path.join(folder, name))
			.filter((file) => fs.existsSync(file))
	);
	return [...names, ...found];
}

/** Prima chi può creare un ambiente, poi la versione più recente. */
export function bestPython(found: PythonFound[]): PythonFound | null {
	const [best] = [...found].sort(
		(a, b) => Number(b.canCreate) - Number(a.canCreate) || b.minor - a.minor
	);
	return best ?? null;
}

/** newest: ultima versione 3.x accettata da chi chiama */
export async function findPython(newest = NEWEST): Promise<PythonFound | null> {
	const files = [...new Set(await candidates())];
	const answers = await Promise.all(
		files.map((file) => run(file, ["-I", "-c", PROBE]))
	);
	return bestPython(
		answers
			.map((answer) => readProbe(answer))
			.filter((python) => python !== null && python.minor <= newest)
	);
}

/**
 * L'ambiente Python del toolkit: sta nei dati dell'app e non tocca il Python
 * dell'utente. ready.json dice con quali pacchetti è stato preparato: quando
 * un aggiornamento dell'app li cambia, va preparato di nuovo.
 */
export class PythonEnvironment {
	constructor(
		private readonly folder: string,
		private readonly requirements: string
	) {}

	get python(): string {
		return process.platform === "win32"
			? path.join(this.folder, "python", "Scripts", "python.exe")
			: path.join(this.folder, "python", "bin", "python3");
	}

	get cache(): string {
		return path.join(this.folder, "cache");
	}

	private get marker(): string {
		return path.join(this.folder, "ready.json");
	}

	private fingerprint(): string {
		const text = fs
			.readFileSync(this.requirements, "utf8")
			.replace(/\r\n/g, "\n");
		return createHash("sha256").update(text).digest("hex");
	}

	isReady(): boolean {
		try {
			const saved = JSON.parse(fs.readFileSync(this.marker, "utf8"));
			return (
				saved.requirements === this.fingerprint() && fs.existsSync(this.python)
			);
		} catch {
			return false;
		}
	}

	/** Il toolkit non parte: la pagina deve proporre di rifare la preparazione. */
	forget(): void {
		fs.rmSync(this.marker, { force: true });
	}

	async prepare(
		python: string,
		progress: (stage: "environment" | "packages") => void
	): Promise<void> {
		this.forget();
		fs.mkdirSync(this.folder, { recursive: true });
		progress("environment");
		const target = path.join(this.folder, "python");
		await this.step(python, ["-I", "-m", "venv", "--clear", target]);
		progress("packages");
		await this.step(this.python, [
			"-I",
			"-m",
			"pip",
			"install",
			"--disable-pip-version-check",
			"--no-input",
			"--only-binary=:all:",
			"-r",
			this.requirements,
		]);
		fs.writeFileSync(
			this.marker,
			JSON.stringify({ requirements: this.fingerprint(), python })
		);
	}

	private step(file: string, args: string[]): Promise<void> {
		return new Promise((resolve, reject) => {
			const child = spawn(file, args, {
				windowsHide: true,
				env: cleanEnv(),
				stdio: ["ignore", "pipe", "pipe"],
			});
			let output = "";
			const keep = (data: Buffer) => {
				output = (output + data.toString()).slice(-4000);
			};
			child.stdout.on("data", keep);
			child.stderr.on("data", keep);
			child.on("error", reject);
			child.on("close", (code) =>
				code === 0
					? resolve()
					: reject(new Error(output.trim() || `Python: codice ${code}`))
			);
		});
	}
}
