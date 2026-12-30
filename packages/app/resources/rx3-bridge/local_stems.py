# SPDX-License-Identifier: GPL-3.0-only
"""Separa voce e batteria di un brano sul computer, per la pagina Stems.

Il motore e' quello del toolkit (app/stems): lo stesso ambiente Python e gli
stessi modelli servono a tutte e due le pagine, quindi si scaricano una volta.
Qui si scelgono i modelli, si controlla lo scaricamento e si scrivono i file
come li vuole l'app: "<brano> [vocals].flac".

Uso da solo: python local_stems.py <cartella rx3-mods> [cartella di ffmpeg]
stampa lo stato del motore. Bastano i moduli standard di Python, cosi' l'app
lo sa anche prima di preparare l'ambiente del toolkit.
"""
import contextlib
import dataclasses
import json
import os
import pathlib
import re
import shutil
import ssl
import subprocess
import sys
import tempfile
import threading

MEGABYTE = 1_000_000
READY_NAME = "rx3-toolkit-models.json"
PERCENT = re.compile(r"(\d{1,3})%")
PIP_PROGRESS = re.compile(r"Progress (\d+) of (\d+)")
PEAK = re.compile(r"Peak level dB:\s*(-?\d+(?:\.\d+)?)")
SAMPLE_RATE = "44100"


@dataclasses.dataclass(frozen=True)
class Model:
    """Un modello e come usarlo per un solo stem."""

    file: str
    architecture: str
    megabytes: int
    # quante volte la barra del motore va da 0 a 100 per un brano
    passes: int = 1
    values: dict = dataclasses.field(default_factory=dict)


# MelBand RoFormer di Kimberley Jensen per la voce e Demucs v4 "ft" per la
# batteria, tutti e due con licenza MIT. Sono modelli PyTorch.
BEST = {
    "vocals": Model("vocals_mel_band_roformer.ckpt", "MDXC", 913),
    "drums": Model("htdemucs_ft.yaml", "Demucs", 336, passes=4, values={"demucs_shifts": 1}),
}
# Dove PyTorch non arriva alla scheda video quei modelli sarebbero troppo lenti.
LIGHT = {
    "vocals": Model("Kim_Vocal_2.onnx", "MDX", 67),
    "drums": Model("htdemucs.yaml", "Demucs", 84, values={"demucs_shifts": 1}),
}
STEM_NAMES = {"vocals": "Vocals", "drums": "Drums"}
# Quanto scarica pip, in MB: PyTorch e tutto il resto.
PACKAGES_MB = {"cuda": (1960, 300), "rocm": (4000, 300), "mps": (90, 260)}
LEGACY_CUDA_MB = (2640, 300)
OTHER_PACKAGES_MB = (160, 300)
# Come si riconosce il PyTorch per la scheda video dal suo numero di versione.
TORCH_BUILDS = {"cuda": "+cu", "rocm": "+rocm"}


def _toolkit():
    """Il toolkit si importa solo dopo che la sua cartella e' in sys.path."""
    from app.stems import engine, processes, provisioning, separation

    return engine, processes, provisioning, separation


def adapt():
    """Corregge l'installazione del toolkit, per la pagina Stems e per Mod."""
    _, _, provisioning, _ = _toolkit()
    install_packages = provisioning.install_packages
    subprocess_environment = provisioning.Runtime.subprocess_environment

    def commands(environment, profile):
        """torchvision deve venire dallo stesso indice di PyTorch.

        Il motore la richiede senza dire quale: con l'ultima pip cambierebbe
        PyTorch con quello di PyPI, che su Windows non usa la scheda video.
        torch-directml invece sceglie da solo la versione di tutti e due.
        """
        torch = None
        for label, command in install_packages(environment, profile):
            if "--index-url" in command and profile.key != "directml":
                torch = command[-1]
                command = [*command, "torchvision"]
            elif torch:
                command = [*command, torch]
            yield label, command

    def variables(runtime):
        values = subprocess_environment(runtime)
        bundle = _certificates(runtime, provisioning.data_directory())
        if bundle:
            values.setdefault("REQUESTS_CA_BUNDLE", str(bundle))
        return values

    provisioning.install_packages = commands
    provisioning.Runtime.subprocess_environment = variables


def _package_file(runtime, name):
    """Un file dei pacchetti installati, o None."""
    for folder in ("Lib/site-packages", "lib/python*/site-packages"):
        for path in runtime.environment.glob(f"{folder}/{name}"):
            return path
    return None


def _certificates(runtime, folder):
    """I certificati del motore insieme a quelli di cui si fida il sistema.

    Gli antivirus che controllano il traffico lo firmano con un certificato
    loro: Windows lo conosce, l'elenco usato dal motore per scaricare no.
    """
    known = _package_file(runtime, "certifi/cacert.pem")
    if not known:
        return None
    system = ssl.create_default_context().get_ca_certs(binary_form=True)
    text = known.read_text(encoding="utf-8") + "\n" + "".join(
        ssl.DER_cert_to_PEM_cert(certificate) for certificate in system)
    bundle = folder / "certificates.pem"
    if not bundle.is_file() or bundle.read_text(encoding="utf-8") != text:
        bundle.write_text(text, encoding="utf-8")
    return bundle


def acceleration():
    _, _, provisioning, _ = _toolkit()
    key = provisioning.installed_accelerator() or provisioning.AUTOMATIC
    profile = provisioning.resolve_acceleration(key)
    # torch-directml si ferma a Python 3.12: oltre, si separa con il processore
    if profile.key == "directml" and sys.version_info >= (3, 13):
        return provisioning.resolve_acceleration("cpu")
    return profile


def models(profile):
    return BEST if profile.accelerates_torch else LIGHT


def _ready_file():
    _, _, provisioning, _ = _toolkit()
    return provisioning.data_directory() / READY_NAME


def _downloaded():
    """I modelli scaricati per intero: nome -> {file: dimensione}."""
    try:
        known = json.loads(_ready_file().read_text(encoding="utf-8"))
        return known if isinstance(known, dict) else {}
    except (OSError, ValueError):
        return {}


def has_model(model, folder):
    files = _downloaded().get(model.file)
    if not files:
        return False
    try:
        return all((folder / name).stat().st_size == size for name, size in files.items())
    except OSError:
        return False


def _packages_mb(profile):
    _, _, provisioning, _ = _toolkit()
    if profile.torch_index == provisioning.LEGACY_CUDA_WHEEL_INDEX:
        return LEGACY_CUDA_MB
    return PACKAGES_MB.get(profile.key, OTHER_PACKAGES_MB)


def _installed(runtime, profile):
    """Se il motore c'e' ed e' quello giusto per la scheda video."""
    if not runtime.ready:
        return False
    build = TORCH_BUILDS.get(profile.key)
    if not build or not runtime.managed:
        return True
    version = _package_file(runtime, "torch/version.py")
    return version is not None and build in version.read_text(encoding="utf-8")


def status():
    """Se il computer puo' gia' separare, con che cosa, e quanto manca da scaricare."""
    _, _, provisioning, _ = _toolkit()
    runtime = provisioning.detect()
    profile = acceleration()
    missing = [model for model in models(profile).values() if not has_model(model, runtime.models)]
    megabytes = sum(model.megabytes for model in missing)
    installed = _installed(runtime, profile)
    if not installed:
        megabytes += sum(_packages_mb(profile))
    return {"ready": installed and not missing, "device": profile.key,
            "light": not profile.accelerates_torch, "megabytes": megabytes}


class Task:
    """Un lavoro in corso: a che punto e', e come si ferma."""

    def __init__(self, report):
        _, processes, _, _ = _toolkit()
        self._processes = processes
        self._report = report
        self._last = None
        self._cancelled = threading.Event()
        self._stoppers = []
        self.control = processes.Control()

    def report(self, **fields):
        if fields != self._last:
            self._last = fields
            self._report(**fields)

    def on_cancel(self, stop):
        self._stoppers.append(stop)

    def cancel(self):
        self._cancelled.set()
        self.control.cancel()
        for stop in self._stoppers:
            stop()

    def checkpoint(self):
        if self._cancelled.is_set():
            raise self._processes.Cancelled()

    def run(self, command):
        """Un programma da aspettare; se fallisce, l'errore dice che cosa ha scritto."""
        with self.control.bind():
            result = self._processes.run([str(part) for part in command], stdin=subprocess.DEVNULL,
                                         stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        self.checkpoint()
        text = result.stderr.decode("utf-8", "replace")
        if result.returncode:
            raise RuntimeError(text.strip()[-600:] or f"{command[0]}: {result.returncode}")
        return text


# --- preparazione -------------------------------------------------------------


@contextlib.contextmanager
def _workspace(parent):
    """Una cartella provvisoria; via anche quelle rimaste da un'interruzione."""
    parent.mkdir(parents=True, exist_ok=True)
    for old in parent.glob(".rx3-toolkit-*"):
        shutil.rmtree(old, ignore_errors=True)
    with tempfile.TemporaryDirectory(prefix=".rx3-toolkit-", dir=parent,
                                     ignore_cleanup_errors=True) as name:
        yield pathlib.Path(name)


@contextlib.contextmanager
def _temporary_files(folder):
    """I programmi avviati qui dentro tengono in folder i loro file provvisori."""
    before = {name: os.environ.get(name) for name in ("TMPDIR", "TEMP", "TMP")}
    os.environ.update(dict.fromkeys(before, str(folder)))
    try:
        yield
    finally:
        for name, value in before.items():
            if value is None:
                os.environ.pop(name, None)
            else:
                os.environ[name] = value


@contextlib.contextmanager
def _app_provisioning(provisioning, python):
    """Il Python lo ha gia' trovato l'app, e pip scrive quanti byte ha scaricato.

    Il primo comando aggiorna pip: quello di prima puo' non conoscere l'opzione.
    Senza --no-cache-dir resterebbero sul disco altri 2 GB di pacchetti, e pip
    interrotto lascia in giro cio' che ha scaricato: lo si tiene qui e si toglie.
    """
    original = provisioning.install_packages
    find_python = provisioning.host_python

    def commands(environment, profile):
        for number, (label, command) in enumerate(original(environment, profile)):
            command = [*command, "--no-cache-dir"]
            yield label, [*command, "--progress-bar", "raw"] if number else command

    provisioning.install_packages = commands
    provisioning.host_python = lambda: pathlib.Path(python)
    try:
        with _workspace(provisioning.data_directory()) as folder, _temporary_files(folder):
            yield
    finally:
        provisioning.install_packages = original
        provisioning.host_python = find_python


class Download:
    """Una sola barra per tutta la preparazione, in MB."""

    def __init__(self, task, total):
        self.task, self.total = task, total
        self.stage, self.base, self.size = "packages", 0, 0
        self.finished = self.current = 0

    def begin(self, stage, size):
        self.base += self.size
        self.stage, self.size = stage, size
        self.finished = self.current = 0
        self.show(0)

    def show(self, megabytes):
        done = self.base + min(megabytes, self.size)
        self.task.report(stage=self.stage, megabytes=round(done), total=self.total)

    def pip(self, line):
        found = PIP_PROGRESS.search(line)
        if not found:
            return
        done, size = int(found[1]), int(found[2])
        self.current = done
        self.show((self.finished + self.current) / MEGABYTE)
        if done >= size:
            self.finished += size
            self.current = 0


def install(task, python):
    """Scarica cio' che manca: PyTorch, il motore e i modelli."""
    _, _, provisioning, _ = _toolkit()
    profile = acceleration()
    download = Download(task, status()["megabytes"])
    runtime = provisioning.detect()
    if not _installed(runtime, profile):
        torch, packages = _packages_mb(profile)

        def progress(line):
            if line.startswith("Installing PyTorch") and ":" not in line:
                download.begin("torch", torch)
            elif line.startswith("Installing audio-separator") and ":" not in line:
                download.begin("engine", packages)
            else:
                download.pip(line)

        download.begin("environment", 0)
        with task.control.bind(), _app_provisioning(provisioning, python):
            provisioning.provision(progress=progress, accelerator=profile.key)
        runtime = provisioning.detect()
    _check_card(task, runtime, profile)
    for model in models(profile).values():
        if not has_model(model, runtime.models):
            download.begin("models", model.megabytes)
            _fetch(task, runtime, model, download)
    return status()


def _check_card(task, runtime, profile):
    """Con i driver vecchi PyTorch usa il processore senza dirlo: un brano durerebbe ore."""
    if profile.key not in TORCH_BUILDS or not runtime.managed:
        return
    engine, processes, _, _ = _toolkit()
    with task.control.bind():
        result = processes.run(
            [str(engine.interpreter(runtime)), "-I", "-c",
             "import torch; raise SystemExit(not torch.cuda.is_available())"],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    task.checkpoint()
    if result.returncode:
        _log(result.stderr)
        raise RuntimeError("CARD_NOT_USABLE")


def _log(output):
    """Il motivo per esteso di un errore, per chi legge i messaggi dell'app."""
    print(output.decode("utf-8", "replace").strip()[-2000:], file=sys.stderr, flush=True)


def _fetch(task, runtime, model, download):
    """Scarica un modello in una cartella a parte: a meta' non si deve poter usare."""
    _, processes, _, _ = _toolkit()
    with _workspace(runtime.models) as incoming:
        done = threading.Event()

        def watch():
            while not done.wait(0.5):
                with contextlib.suppress(OSError):
                    size = sum(path.stat().st_size for path in incoming.iterdir())
                    download.show(size / MEGABYTE)

        threading.Thread(target=watch, daemon=True).start()
        try:
            with task.control.bind():
                result = processes.run(
                    [str(runtime.separator), f"--model_filename={model.file}", "--download_model_only",
                     f"--model_file_dir={incoming}", "--log_level=warning"],
                    stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                    # per il motore conta questa cartella, piu' dell'opzione qui sopra
                    env={**runtime.subprocess_environment(),
                         "AUDIO_SEPARATOR_MODEL_DIR": str(incoming)})
        finally:
            done.set()
        task.checkpoint()
        if result.returncode:
            _log(result.stderr)
            if b"requests.exceptions." in result.stderr:
                raise RuntimeError("DOWNLOAD_FAILED")
            raise RuntimeError(result.stderr.decode("utf-8", "replace").strip().splitlines()[-1][:300]
                               if result.stderr.strip() else f"audio-separator: {result.returncode}")
        files = {}
        if not (incoming / model.file).is_file():
            raise RuntimeError("DOWNLOAD_FAILED")
        for path in sorted(incoming.iterdir()):
            files[path.name] = path.stat().st_size
            os.replace(path, runtime.models / path.name)
    # gli elenchi *_data.json e download_checks.json li aggiorna il motore stesso
    known = {**_downloaded(), model.file: {
        name: size for name, size in files.items() if not name.endswith(".json")}}
    _ready_file().write_text(json.dumps(known, indent=2) + "\n", encoding="utf-8")


# --- separazione --------------------------------------------------------------


class Separator:
    """Tiene caricato l'ultimo modello, cosi' il brano dopo parte subito."""

    def __init__(self):
        self._engine = None
        self._config = None

    def release(self):
        """Libera la memoria della scheda video."""
        engine, self._engine, self._config = self._engine, None, None
        if engine:
            engine.close()

    def _prepare(self, runtime, profile, role, model):
        engine, _, _, separation = _toolkit()
        settings = separation.Settings(model=model.file, accelerator=profile.key, values=model.values)
        config = engine.configuration(settings, model.architecture, (role,), runtime, profile)
        config["options"]["output_single_stem"] = STEM_NAMES[role]
        if config != self._config:
            self.release()
            self._engine, self._config = engine.AudioSeparatorEngine(runtime, config), config
        return self._engine

    def separate(self, task, source, folder, name, role):
        """Scrive "<name> [role].flac" in folder; con la voce anche la strumentale."""
        _, _, provisioning, _ = _toolkit()
        runtime = provisioning.detect()
        profile = acceleration()
        model = models(profile)[role]
        if not runtime.ready or not has_model(model, runtime.models):
            raise RuntimeError("Il motore di separazione non è pronto: preparalo dalla pagina Stems.")
        ffmpeg = [runtime.ffmpeg, "-hide_banner", "-nostdin", "-y"]
        folder = pathlib.Path(folder)
        task.report(percent=0)
        with tempfile.TemporaryDirectory(prefix="rx3-toolkit-stems-") as directory:
            work = pathlib.Path(directory)
            # Come lo legge ffmpeg, senza il silenzio aggiunto dagli MP3: e' da
            # li' che stems.py allinea poi lo stem al brano sulla console.
            mix = work / "mix.wav"
            task.run([*ffmpeg, "-i", source, "-map", "0:a:0", "-vn", "-ar", SAMPLE_RATE,
                      "-ac", "2", "-c:a", "pcm_f32le", mix])
            stem = self._run(task, runtime, profile, role, model, mix, work / "out")
            gain = self._gain(task, ffmpeg, mix, model)
            folder.mkdir(parents=True, exist_ok=True)
            written = [self._write(task, [*ffmpeg, "-i", stem], f"pan=stereo|c0={gain}*c0|c1={gain}*c1",
                                   folder, f"{name} [{role}].flac", work)]
            # quella che c'e' gia' resta, come quando separa LALAL.AI
            if role == "vocals" and not any(
                    "[instrumental]" in path.name.lower() for path in folder.iterdir()):
                difference = (f"[0:a][1:a]amerge=inputs=2,"
                              f"pan=stereo|c0=c0-{gain}*c2|c1=c1-{gain}*c3")
                written.append(self._write(task, [*ffmpeg, "-i", mix, "-i", stem], difference,
                                           folder, f"{name} [instrumental].flac", work))
        task.report(percent=100)
        return written

    @staticmethod
    def _gain(task, ffmpeg, mix, model):
        """MDX e MDXC abbassano i brani che superano il massimo: lo stem va riportato su."""
        if model.architecture not in ("MDX", "MDXC"):
            return 1
        levels = PEAK.findall(task.run([
            *ffmpeg, "-i", mix, "-af", "astats=measure_perchannel=none:measure_overall=Peak_level",
            "-f", "null", "-"]))
        peak = 10 ** (float(levels[-1]) / 20) if levels else 1
        return round(max(peak, 1), 6)

    @staticmethod
    def _write(task, inputs, filters, folder, name, work):
        """FLAC a 16 bit, che appare nella cartella solo quando e' completo."""
        local = work / "stem.flac"
        task.run([*inputs, "-filter_complex", f"{filters},aresample=osf=s16:dither_method=triangular",
                  "-c:a", "flac", local])
        partial = folder / f".rx3-toolkit-{os.getpid()}.part"
        try:
            with local.open("rb") as origin, partial.open("wb") as copy:
                while block := origin.read(1 << 20):
                    task.checkpoint()
                    copy.write(block)
            os.replace(partial, folder / name)
        finally:
            partial.unlink(missing_ok=True)
        return str(folder / name)

    def _run(self, task, runtime, profile, role, model, source, output):
        engine, processes, _, _ = _toolkit()
        output.mkdir()
        separator = self._prepare(runtime, profile, role, model)
        # fuori da task.control: il processo resta vivo per il brano dopo
        process = separator.submit(source, output)

        def stop():
            if process.poll() is None:
                processes.stop(process)

        task.on_cancel(stop)
        task.checkpoint()
        answer, transcript = self._follow(task, process, model.passes, engine.PREFIX)
        if not answer or not answer.get("ok"):
            self.release()
            task.checkpoint()
            detail = (answer or {}).get("error") or transcript.strip()[-600:]
            raise RuntimeError(f"Separazione non riuscita: {detail}")
        try:
            return separator.outputs(output, (role,))[role]
        except engine.OutputError as error:
            raise RuntimeError(f"Separazione non riuscita: {error}") from error

    @staticmethod
    def _follow(task, process, passes, prefix):
        """Legge il motore fino alla risposta; le sue barre diventano una percentuale."""
        line = transcript = ""
        done = last = 0
        while character := process.stdout.read(1):
            if character in "\r\n":
                if line.startswith(prefix):
                    return json.loads(line[len(prefix):]), transcript
                transcript = (transcript + line + "\n")[-4000:]
                line = ""
                continue
            line += character
            if character == "%" and (found := PERCENT.search(line[-5:])):
                percent = int(found[1])
                if percent < last:
                    done = min(done + 1, passes - 1)
                last = percent
                # il resto della barra e' per scrivere i file
                task.report(percent=round((done + percent / 100) / passes * 95))
        return None, transcript + line


def main():
    sys.path.insert(0, sys.argv[1])
    if len(sys.argv) > 2:
        os.environ["PATH"] = os.environ.get("PATH", "") + os.pathsep + sys.argv[2]
    print(json.dumps(status()))


if __name__ == "__main__":
    main()
