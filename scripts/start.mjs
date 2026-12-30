/*
 * Avvia l'app dal codice: compila quello che è cambiato e apre la finestra.
 *
 *   pnpm start
 */
import { spawnSync } from "node:child_process";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");

function pnpm(...args) {
	const { status } = spawnSync("pnpm", args, {
		cwd: root,
		stdio: "inherit",
		// su Windows pnpm è un .cmd
		shell: process.platform === "win32",
	});
	if (status) process.exit(status);
}

pnpm("exec", "turbo", "run", "build", "--output-logs=errors-only");
pnpm("--filter", "xdj-rx3-toolkit", "dev");
