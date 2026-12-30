import { beforeEach, describe, expect, it, vi } from "vitest";

/** L'app vista dalla pagina: conta quante volte si controlla il motore. */
function fakeApp(state: string, engine = "lalal") {
	const calls = { status: 0 };
	const invoke = vi.fn(async (channel: string) => {
		if (channel === "stems:getSettings") return { engine };
		if (channel === "stems:localStatus") {
			calls.status++;
			return { state, megabytes: 10 };
		}
	});
	vi.stubGlobal("window", { api: { invoke, receive: vi.fn() } });
	return calls;
}

async function load() {
	vi.resetModules();
	const { useStemEngine } = await import("@/use/stem-engine");
	return useStemEngine();
}

describe("stem engine", () => {
	beforeEach(() => vi.unstubAllGlobals());

	it("does not check this computer while LALAL.AI is in use", async () => {
		const calls = fakeApp("ready");
		const { loadStemEngine } = await load();
		await loadStemEngine();
		expect(calls.status).toBe(0);
	});

	it.each(["ready", "setup", "python"])(
		"checks this computer once however often it is chosen (%s)",
		async (state) => {
			const calls = fakeApp(state);
			const { loadStemEngine, chooseStemEngine, stemEngine } = await load();
			await loadStemEngine();
			for (let i = 0; i < 4; i++) {
				await chooseStemEngine("local");
				await chooseStemEngine("lalal");
			}
			expect(calls.status).toBe(1);
			expect(stemEngine.local?.state).toBe(state);
		}
	);

	it("shares a check still running when clicking back and forth", async () => {
		const calls = fakeApp("ready");
		const { chooseStemEngine } = await load();
		await Promise.all([
			chooseStemEngine("local"),
			chooseStemEngine("lalal"),
			chooseStemEngine("local"),
		]);
		expect(calls.status).toBe(1);
	});

	it("checks again when the page reopens, until the engine is ready", async () => {
		const setup = fakeApp("setup", "local");
		const first = await load();
		await first.loadStemEngine();
		await first.loadStemEngine();
		expect(setup.status).toBe(2);

		const ready = fakeApp("ready", "local");
		const second = await load();
		await second.loadStemEngine();
		await second.loadStemEngine();
		expect(ready.status).toBe(1);
	});
});
