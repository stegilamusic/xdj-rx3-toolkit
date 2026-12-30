import { describe, expect, it } from "vitest";
import fs from "node:fs";
import path from "node:path";

const read = (file: string) =>
	fs.readFileSync(path.join(import.meta.dirname, file), "utf8");

describe("canali tra interfaccia e app", () => {
	it("ogni richiesta gestita dall'app è permessa in preload.ts", () => {
		const handled = ["main.ts", "rx3-toolkit/index.ts"].flatMap((file) =>
			[...read(file).matchAll(/ipcMain\.handle\(\s*"([^"]+)"/g)].map(
				(match) => match[1]
			)
		);
		const allowed = read("preload.ts");
		expect(handled.length).toBeGreaterThan(30);
		expect(
			handled.filter((channel) => !allowed.includes(`"${channel}"`))
		).toEqual([]);
	});
});
