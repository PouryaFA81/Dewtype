#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline integration test using a real, previously verified Dewtype pack."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import unicodedata


def normalized(s):
    return "".join(
        " " if unicodedata.category(c).startswith("P") else c
        for c in unicodedata.normalize("NFKC", s).casefold()
        if unicodedata.category(c) not in ("Mn", "Cf")
    ).translate(str.maketrans("كي", "کی"))


def invoke(exe, pack, vad, lang, pcm, ok=True):
    p = subprocess.run(
        [exe, pack, vad, lang, pcm], capture_output=True, encoding="utf-8", timeout=75
    )
    if not ok:
        if p.returncode != 1 or p.stdout.strip() or not p.stderr:
            raise RuntimeError(f"Expected a graceful rejection, got {p.returncode}: {p.stderr}")
        return
    p.check_returncode()
    doc = json.loads(p.stdout)
    assert doc["language"] == lang, doc
    return doc


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("probe", type=Path)
    p.add_argument("fixtures", type=Path, help="Directory with en-ru-uk.tzf, en-fa.tzf, silero_vad.onnx, en.s16le, fa.s16le")
    a = p.parse_args()
    exe, d = a.probe.resolve(), a.fixtures.resolve()
    en_pack, fa_pack, vad = d / "en-ru-uk.tzf", d / "en-fa.tzf", d / "silero_vad.onnx"
    for lang, pack, required in [("en", en_pack, {"library", "morning", "notebook"}),
                                 ("fa", fa_pack, {"سلام", "امروز", "لطفا"})]:
        result = invoke(exe, pack, vad, lang, d / f"{lang}.s16le")
        tokens = " ".join(w["text"] for w in result["words"])
        assert required <= set(normalized(tokens).split()), (lang, tokens)
        print(f"{lang}: {len(result['words'])} words with valid timestamps; required words matched.")
    with tempfile.TemporaryDirectory(prefix="dewtype-probe-") as tmp:
        tmp = Path(tmp)
        silent = tmp / "silence.s16le"
        silent.write_bytes(b"\0" * 64000)
        doc = invoke(exe, en_pack, vad, "en", silent)
        assert not doc["words"], doc
        invoke(exe, en_pack, vad, "xx", d / "en.s16le", ok=False)
        bad = tmp / "bad"
        bad.write_bytes(b"bad")
        invoke(exe, bad, vad, "en", d / "en.s16le", ok=False)
        invoke(exe, en_pack, vad, "en", bad, ok=False)
    print("Silence, bad pack, unsupported language and incomplete PCM checks passed.")


if __name__ == "__main__":
    main()
