# SPDX-License-Identifier: GPL-3.0-only
"""Il toolkit RX3 dentro RX3 Toolkit, senza la sua finestra.

Uso: python server.py <cartella rx3-mods> [cartella di ffmpeg]

Parla con l'app (packages/app/src/rx3-toolkit) un oggetto JSON per riga.
Dall'app: {"type":"call","id","method","args"}, {"type":"dialog","id","result"},
{"type":"close"}. Verso l'app: "ready", "answer", "dialog", "busy", "progress"
(a che punto e' un lavoro della pagina Stems), "stay" (l'utente ha scelto di non
chiudere) e "closed". Quando stdin finisce,
l'attivita' in corso viene annullata e il processo esce.

I file di rx3-mods non si modificano: quello che serve all'app si aggiunge
da qui, prima di importare il ponte del toolkit.
"""
import itertools
import json
import math
import os
import pathlib
import re
import shutil
import subprocess
import sys
import threading
import types

HERE = pathlib.Path(__file__).resolve().parent
EXIT_WAIT = 20


def private_streams():
    """Tiene per il protocollo stdin e stdout veri, e ne da' altri ai figli.

    ffmpeg e gli altri programmi ereditano i canali standard: leggerebbero le
    richieste dell'app o scriverebbero in mezzo alle risposte.
    """
    requests = os.fdopen(os.dup(0), "rb")
    answers = os.fdopen(os.dup(1), "wb")
    nothing = os.open(os.devnull, os.O_RDONLY)
    os.dup2(nothing, 0)
    os.close(nothing)
    os.dup2(2, 1)
    sys.stdout = sys.stderr
    return requests, answers


class Link:
    """Le righe verso l'app, una alla volta."""

    def __init__(self, stream):
        self.stream = stream
        self.lock = threading.Lock()

    def send(self, kind, /, **fields):
        line = json.dumps({"type": kind, **fields}).encode("ascii") + b"\n"
        with self.lock:
            self.stream.write(line)
            self.stream.flush()


class Window:
    """La finestra come la vede il toolkit: le scelte le mostra l'app."""

    def __init__(self, link, text):
        self.link = link
        self.text = text
        self.numbers = itertools.count(1)
        self.waiting = {}

    def _ask(self, kind, **fields):
        number = next(self.numbers)
        slot = {"done": threading.Event(), "result": None}
        self.waiting[number] = slot
        self.link.send("dialog", id=number, kind=kind, **fields)
        slot["done"].wait()
        return slot["result"]

    def answer(self, number, result):
        slot = self.waiting.pop(number, None)
        if slot:
            slot["result"] = result
            slot["done"].set()

    def create_file_dialog(self, dialog, directory="", allow_multiple=False, file_types=()):
        return self._ask(dialog, directory=directory, multiple=bool(allow_multiple),
                         types=[str(item) for item in file_types])

    def create_confirmation_dialog(self, title, body):
        return bool(self._ask("confirm", title=title, body=body,
                              accept=self.text("bridge.stopAndQuit"), cancel=self.text("common.cancel")))

    def destroy(self):
        self.link.send("closed")


def stand_in_webview():
    """Il toolkit importa webview solo per i nomi delle finestre di scelta."""
    module = types.ModuleType("webview")
    module.FileDialog = types.SimpleNamespace(OPEN="open", FOLDER="folder", SAVE="save")
    sys.modules["webview"] = module


def add_languages():
    """Aggiunge le lingue di locales/ ai testi del toolkit.

    Un file con il nome di una lingua che il toolkit ha gia' ne cambia solo i
    testi che contiene; una lingua nuova parte dall'inglese.
    """
    from app import localization

    texts = {locale: dict(messages) for locale, messages in localization.catalogs().items()}
    for path in sorted((HERE / "locales").glob("*.json")):
        messages = json.loads(path.read_text(encoding="utf-8"))
        texts[path.stem] = {**texts.get(path.stem, texts["en"]), **messages}
    localization.SUPPORTED = tuple(texts)
    localization.catalogs = lambda: texts


def measure(path):
    """Durata in secondi letta da ffmpeg: l'app non contiene ffprobe."""
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg or not pathlib.Path(path).is_file():
        return None
    result = subprocess.run([ffmpeg, "-hide_banner", "-nostdin", "-i", str(path)],
                            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    found = re.search(rb"Duration: (\d+):(\d\d):(\d\d(?:\.\d+)?)", result.stderr)
    if not found or b"Audio:" not in result.stderr:
        return None
    seconds = int(found[1]) * 3600 + int(found[2]) * 60 + float(found[3])
    return seconds if math.isfinite(seconds) and seconds > 0 else None


def do_without_ffprobe():
    if shutil.which("ffprobe"):
        return
    from app.services import samples

    samples._duration = lambda path, _ffprobe: measure(path)


def size(megabytes, locale):
    """"121 MB" o "3,5 GB", nella lingua della pagina."""
    from app.localization import translate

    if megabytes < 1000:
        return translate("unit.mb", locale, value=megabytes)
    value = f"{megabytes / 1000:.1f}"
    return translate("unit.gb", locale, value=value if locale == "en" else value.replace(".", ","))


def make_bridge(link):
    from app.localization import Message, error_message, translate
    from app.stems import processes
    from app.ui import bridge as toolkit
    import local_stems

    class AppBridge(toolkit.Bridge):
        """Il ponte del toolkit, che avvisa l'app quando un'attivita' e' in corso."""

        def _claim(self, *args, **kwargs):
            super()._claim(*args, **kwargs)
            link.send("busy", running=True)

        def _settle(self, *args, **kwargs):
            super()._settle(*args, **kwargs)
            link.send("busy", running=False)

        # Le operazioni della pagina Stems dell'app rispondono a lavoro finito.

        def _work(self, kind, message, work, title=""):
            def report(**fields):
                link.send("progress", **fields)
                # la stessa cosa per la barra delle attivita' della pagina Mod
                percent = fields.get("percent")
                detail = {"current": title, "trackProgress": percent}
                if percent is None:
                    done, total = fields["megabytes"], fields["total"]
                    percent = round(100 * done / total) if total else 0
                    detail = {"diagnostic": translate("ui.transfer", self._locale,
                                                      done=size(done, self._locale),
                                                      total=size(total, self._locale))}
                self._step(Message(message), percent, detail)

            self._claim(kind, Message(message))
            try:
                task = local_stems.Task(report)
                self._watch(task.cancel)
                task.checkpoint()
                value = work(task)
            except processes.Cancelled:
                self._settle("cancelled", Message("job.cancelled"))
                return {"cancelled": True}
            except Exception as error:
                self._settle("failed", Message("job.failed"), error=error_message(error))
                raise
            else:
                self._settle("done", Message("job.done"))
                return value
            finally:
                # l'esito lo racconta la pagina Stems: a Mod non deve restare
                with self._lock:
                    if self._job["state"] != "running":
                        self._job = toolkit.idle_job()

        @toolkit.answered
        def app_stems_install(self, python):
            return self._work("runtime", "job.runtime",
                              lambda task: local_stems.install(task, python))

        @toolkit.answered
        def app_stems_separate(self, source, folder, name, role):
            return self._work("stems", "job.separate", lambda task: {
                "files": separator.separate(task, source, folder, name, role)}, name)

        @toolkit.answered
        def app_stems_release(self):
            separator.release()

    local_stems.adapt()
    separator = local_stems.Separator()
    bridge = AppBridge()
    return bridge, frozenset(toolkit.operations(bridge))


def main():
    root = pathlib.Path(sys.argv[1]).resolve()
    if len(sys.argv) > 2:
        # in fondo: un ffmpeg installato dall'utente, con ffprobe, viene prima
        os.environ["PATH"] = os.environ.get("PATH", "") + os.pathsep + sys.argv[2]
    requests, answers = private_streams()
    link = Link(answers)
    sys.path[:0] = [str(root), str(HERE)]
    stand_in_webview()
    add_languages()
    do_without_ffprobe()
    from app.localization import translate

    bridge, operations = make_bridge(link)
    window = Window(link, lambda key: translate(key, bridge._locale))
    bridge._attach(window)

    def call(number, method, args):
        if method in operations:
            answer = getattr(bridge, method)(*args)
        else:
            answer = {"ok": False, "error": f"unknown operation: {method}"}
        link.send("answer", id=number, answer=answer)

    def close():
        if bridge._on_closing():
            link.send("closed")
        elif not bridge._closing:
            link.send("stay")

    version = (root / "mod/toolkit-version").read_text(encoding="utf-8").strip()
    link.send("ready", version=version, operations=sorted(operations))

    for line in requests:
        request = json.loads(line)
        kind = request["type"]
        if kind == "dialog":
            window.answer(request["id"], request.get("result"))
        elif kind == "close":
            threading.Thread(target=close, daemon=True).start()
        elif kind == "call":
            threading.Thread(target=call, daemon=True, args=(
                request["id"], request["method"], request.get("args") or [])).start()

    # L'app si e' chiusa: nessun file a meta' e nessun processo lasciato aperto.
    bridge.job_cancel()
    bridge._job_done.wait(EXIT_WAIT)
    os._exit(0)


if __name__ == "__main__":
    main()
