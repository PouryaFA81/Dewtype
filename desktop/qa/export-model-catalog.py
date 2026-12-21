#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate desktop constants from the pinned Android catalog until both read a shared manifest."""
import re
from pathlib import Path
import sys

catalog = Path(sys.argv[1]).read_text(encoding="utf-8")
data = {}
commit = re.search(r'const val SOURCE_COMMIT\s*=\s*"([0-9a-f]{40})"', catalog)
if not commit:
    raise SystemExit("Cannot find the pinned upstream model catalog")
for model, factory in [("silero_vad.onnx", r"VadModel\("),
                       ("en-ru-uk.tzf", r'ModelPack\("en-ru-uk", [^\n]+?\),\s*'),
                       ("en-fa.tzf", r'ModelPack\("en-fa", [^\n]+?\),\s*')]:
    match = re.search(factory + r'([\d_]+),\s*([\d_]+),\s*"([0-9a-f]{64})"', catalog)
    if match is None:
        raise SystemExit(f"Cannot match the Android catalog entry for {model}")
    data[model] = (int(match[1].replace("_", "")), int(match[2].replace("_", "")), match[3])
lines = [
    "#pragma once",
    "struct PackRecord { const char *name; int zipped; int unpacked; const char *sha256; };",
    f'inline constexpr char upstream[] = "https://raw.githubusercontent.com/dkaraush/tinyasr/{commit[1]}/models/";',
    "inline constexpr PackRecord desktopPacks[] = {",
]
for name, (zipped, unpacked, sha256) in data.items():
    lines.append(f'    {{"{name}", {zipped}, {unpacked}, "{sha256}"}},')
lines += ["};", ""]
out = Path(sys.argv[2])
out.write_text("\n".join(lines), encoding="utf-8")
