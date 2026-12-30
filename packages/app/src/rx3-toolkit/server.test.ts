import { execFileSync } from "node:child_process";
import path from "node:path";
import { describe, expect, it } from "vitest";
import { findPython } from "./python.js";

const folder = path.resolve(import.meta.dirname, "../../resources/rx3-bridge");
const python = await findPython();

/** Le finestre di scelta: la domanda va all'app, la risposta torna al toolkit. */
const DIALOGS = `
import io, json, sys, threading
sys.dont_write_bytecode = True
sys.path.insert(0, sys.argv[1])
import server

class App(io.BytesIO):
    replies = {"folder": ["E:/"], "open": ["a.wav", "b.wav"], "confirm": True}
    def write(self, line):
        request = json.loads(line)
        asked.append(request)
        threading.Thread(target=window.answer, args=(
            request["id"], self.replies[request["kind"]])).start()

asked = []
window = server.Window(server.Link(App()), lambda key: key)
answers = [
    window.create_file_dialog("folder", directory="E:/"),
    window.create_file_dialog("open", allow_multiple=True, file_types=("Audio (*.wav)",)),
    window.create_confirmation_dialog("Titolo", "Testo"),
]
print(json.dumps({"asked": asked, "answers": answers}))
`;

describe.skipIf(!python)("server.py", () => {
	it("chiede all'app le scelte dell'utente e ne riceve la risposta", () => {
		const { asked, answers } = JSON.parse(
			execFileSync(python!.path, ["-I", "-c", DIALOGS, folder], {
				encoding: "utf8",
				timeout: 20_000,
			})
		);
		expect(answers).toEqual([["E:/"], ["a.wav", "b.wav"], true]);
		expect(asked).toMatchObject([
			{ type: "dialog", id: 1, kind: "folder", directory: "E:/" },
			{
				type: "dialog",
				kind: "open",
				multiple: true,
				types: ["Audio (*.wav)"],
			},
			{
				type: "dialog",
				kind: "confirm",
				title: "Titolo",
				body: "Testo",
				accept: "bridge.stopAndQuit",
				cancel: "common.cancel",
			},
		]);
	});
});
