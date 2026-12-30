import { afterAll, beforeAll, describe, expect, it } from "vitest";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { APP_ORIGIN, Pages } from "./pages.js";

let root: string;
const pages = new Pages();
const open = (address: string) =>
	pages.serve(new Request(`${APP_ORIGIN}${address}`));

beforeAll(() => {
	root = fs.mkdtempSync(path.join(os.tmpdir(), "rx3-pages-"));
	for (const [file, text] of Object.entries({
		"private.txt": "privato",
		"ui/index.html": "interfaccia",
		"ui/assets/main.js": "1",
		"mod/index.html": "mod",
		"mod/app.js": "2",
		"bridge/bridge.js": "3",
	})) {
		fs.mkdirSync(path.join(root, path.dirname(file)), { recursive: true });
		fs.writeFileSync(path.join(root, file), text);
	}
	pages.add("/", path.join(root, "ui"));
	pages.add("/mod/", path.join(root, "mod"), {
		"index.html": (html) => html.toUpperCase(),
	});
	pages.add("/mod/bridge/", path.join(root, "bridge"));
});
afterAll(() => fs.rmSync(root, { recursive: true, force: true }));

describe("pagine dell'app", () => {
	it("apre ogni file dalla sua cartella, con il tipo giusto", async () => {
		expect(await (await open("/")).text()).toBe("interfaccia");
		const script = await open("/assets/main.js");
		expect(script.headers.get("content-type")).toContain("text/javascript");
		expect(await (await open("/mod/app.js")).text()).toBe("2");
		expect(await (await open("/mod/bridge/bridge.js")).text()).toBe("3");
	});

	it("adatta le pagine che lo richiedono", async () => {
		expect(await (await open("/mod/index.html")).text()).toBe("MOD");
	});

	it("non esce mai dalle cartelle dell'app", async () => {
		for (const address of [
			"/..%2fprivate.txt",
			"/assets/..%2f..%2fprivate.txt",
			"/mod/..%5c..%5cprivate.txt",
			"/manca.js",
			"/%E0%A4%A",
		])
			expect((await open(address)).status).toBe(404);
	});
});
