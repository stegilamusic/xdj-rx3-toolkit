# SPDX-License-Identifier: MPL-2.0
"""Certificates for what the separator downloads.

An antivirus that scans web traffic signs every connection with a certificate
of its own. The system trusts it, so browsers and pip do too, but the
separator reads a list that comes with its packages and refuses the
connection. The two lists together let it through, and what neither of them
trusts is still refused.
"""

from __future__ import annotations

import pathlib
import ssl

FILE_NAME = "certificates.pem"


def bundle(packages: pathlib.Path, folder: pathlib.Path) -> pathlib.Path | None:
    """Write both lists in `folder` and return the file, or None without them."""
    try:
        text = (packages / "certifi/cacert.pem").read_text(encoding="utf-8") + "\n"
        text += "".join(
            ssl.DER_cert_to_PEM_cert(certificate) for certificate in
            ssl.create_default_context().get_ca_certs(binary_form=True)
        )
        path = folder / FILE_NAME
        if not path.is_file() or path.read_text(encoding="utf-8") != text:
            folder.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        return path
    except OSError:
        return None
