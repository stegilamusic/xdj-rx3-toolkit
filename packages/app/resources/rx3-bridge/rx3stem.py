# SPDX-License-Identifier: GPL-3.0-only
"""Prepara il file .rx3stem di un brano dai suoi stems già separati.

Uso: python rx3stem.py <cartella rx3-mods> <ffmpeg> <uscita.rx3stem>
         --source <brano> --role vocals=<file> [--role drums=<file>]

Allineamento e formato sono quelli del toolkit (app/stems/stem.py e
app/stems/package.py, MPL-2.0): qui si mettono solo insieme.
"""
import argparse
import hashlib
import os
import pathlib
import sys
import tempfile


def fingerprint(path):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        while block := source.read(1 << 20):
            digest.update(block)
    return digest.hexdigest()


def role(value):
    name, _, path = value.partition("=")
    if name not in ("vocals", "drums") or not path:
        raise argparse.ArgumentTypeError(f"ruolo=percorso, non {value}")
    return name, pathlib.Path(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("toolkit", type=pathlib.Path)
    parser.add_argument("ffmpeg")
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--source", type=pathlib.Path, required=True)
    parser.add_argument("--role", dest="roles", action="append", type=role, required=True)
    args = parser.parse_args()
    sys.path.insert(0, str(args.toolkit))
    from app.stems import package, stem

    files = dict(args.roles)
    with tempfile.TemporaryDirectory(prefix="rx3stem-") as folder:
        encoded = {}
        for name in stem.PREPARED_ROLES:
            if name in files:
                encoded[name] = pathlib.Path(folder) / f"{name}.rx3stem"
                stem.write_stem(files[name], encoded[name], ffmpeg=args.ffmpeg, match_full=args.source)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        partial = args.output.with_name(f".{args.output.stem}.{os.getpid()}.partial")
        try:
            package.write(partial, encoded, None, {"source_sha256": fingerprint(args.source)})
            os.replace(partial, args.output)
        finally:
            partial.unlink(missing_ok=True)


if __name__ == "__main__":
    main()
