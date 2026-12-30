/*
 * Copia nell'app il toolkit di https://github.com/stegilamusic/xdj-rx3-mods
 *
 *   node scripts/sync-rx3-mods.mjs <cartella del repository xdj-rx3-mods>
 *
 * Prima, in quella cartella, va compilata la parte che gira sulla console
 * (Linux, macOS o WSL, con clang e lld):
 *
 *   git fetch https://github.com/Tratosca/rx3-toolkit --tags   # per la versione
 *   make hook CC=clang
 *
 * Tutto finisce in packages/app/resources/rx3-mods, che non si modifica a
 * mano: le correzioni si fanno in xdj-rx3-mods e poi si rilancia questo
 * script. Quello che collega il toolkit all'app sta invece in
 * packages/app/resources/rx3-bridge.
 */
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const target = path.join(root, "packages/app/resources/rx3-mods");
const HOOK = "librx3_core.so";

/** Quello che serve all'app: niente test, strumenti di sviluppo e immagini. */
const WANTED = [
	"app",
	"mod",
	"LICENSE",
	"LEGAL.md",
	"THIRD_PARTY_NOTICES.md",
	"requirements.txt",
	":(exclude)app/preview",
	":(exclude)app/ui/web/design-audit",
];

function fail(message) {
	console.error(message);
	process.exit(1);
}

const source = process.argv[2] && path.resolve(process.argv[2]);
if (!source || !fs.existsSync(path.join(source, "mod/autoexec.sh")))
	fail("Uso: node scripts/sync-rx3-mods.mjs <cartella di xdj-rx3-mods>");

const git = (...args) =>
	execFileSync("git", ["-C", source, ...args], { encoding: "utf8" }).trim();

if (git("status", "--porcelain", "--untracked-files=no"))
	fail("Il toolkit ha modifiche non registrate: fai prima il commit.");

const hook = path.join(source, "build", HOOK);
if (!fs.existsSync(hook))
	fail(`Manca build/${HOOK}: compilalo con "make hook CC=clang".`);
const hookBytes = fs.readFileSync(hook);
if (hookBytes.readUInt32BE(0) !== 0x7f454c46)
	fail(`build/${HOOK} non è un file ELF.`);

// `git describe` dà la versione che si legge nel menu della console
const version = git("describe", "--tags", "--always").replace(/^v/, "");
if (!/^\d+\.\d+\.\d+/.test(version))
	fail(
		"Versione sconosciuta: scarica prima i tag dell'originale (git fetch https://github.com/Tratosca/rx3-toolkit --tags)."
	);

// il contenuto registrato in git, non quello della cartella: su Windows i file
// potrebbero avere i fine riga cambiati, e la console vuole solo LF
const archive = execFileSync(
	"git",
	[
		"-C",
		source,
		"-c",
		"core.autocrlf=false",
		"archive",
		"HEAD",
		"--",
		...WANTED,
	],
	{ maxBuffer: 256 * 1024 * 1024 }
);
fs.rmSync(target, { recursive: true, force: true });
fs.mkdirSync(target, { recursive: true });
execFileSync("tar", ["-xf", "-"], { cwd: target, input: archive });

fs.mkdirSync(path.join(target, "prebuilt"), { recursive: true });
fs.writeFileSync(path.join(target, "prebuilt", HOOK), hookBytes);
fs.writeFileSync(path.join(target, "mod/toolkit-version"), `${version}\n`);
fs.writeFileSync(
	path.join(target, "SOURCE.json"),
	JSON.stringify(
		{
			repository: "https://github.com/stegilamusic/xdj-rx3-mods",
			commit: git("rev-parse", "HEAD"),
			version,
			hook: {
				file: `prebuilt/${HOOK}`,
				sha256: createHash("sha256").update(hookBytes).digest("hex"),
			},
		},
		null,
		"\t"
	) + "\n"
);

console.log(
	`xdj-rx3-mods ${version} copiato in ${path.relative(root, target)}.`
);
