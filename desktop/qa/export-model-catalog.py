#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate the desktop catalog and explicit language routes from Android's pinned catalog."""
import re
from pathlib import Path
import sys

catalog = Path(sys.argv[1]).read_text(encoding="utf-8")
sizes = r'([\d_]+),\s*([\d_]+),\s*"([0-9a-f]{64})"'
language = r'l\("([a-z]+)"(?:,\s*"([a-zA-Z-]+)")?\)'
commit = re.search(r'const val SOURCE_COMMIT\s*=\s*"([0-9a-f]{40})"', catalog)
english = re.search(r'const val DEFAULT_ENGLISH_PACK\s*=\s*"([a-z-]+)"', catalog)
vad = re.search(r'val vad = VadModel\(' + sizes + r'\)', catalog)
entries = re.findall(r'ModelPack\("([a-z-]+)",\s*listOf\(([^\n]+)\),\s*' + sizes + r'\)', catalog)
if not commit or not english or not vad or not entries or len(entries) != catalog.count('ModelPack("'):
    raise SystemExit("Cannot read the complete pinned Android catalog")
packs = {"silero_vad.onnx": vad.groups()}
routes = {}
for pack, spec, zipped, unpacked, sha in entries:
    matches = re.findall(language, spec)
    if not matches or re.sub(language + r'|[ ,]', "", spec) or pack + ".tzf" in packs:
        raise SystemExit(f"Invalid Android model entry: {pack}")
    packs[pack + ".tzf"] = (zipped, unpacked, sha)
    for code, model in matches:
        if code != "en" or pack == english[1]:
            if code in routes:
                raise SystemExit(f"Ambiguous single-language route for {code}")
            routes[code] = (pack + ".tzf", model or code)
if "en" not in routes:
    raise SystemExit("Cannot find Android's default English route")
lines = [
    "#pragma once",
    "struct PackRecord { const char *name; int zipped; int unpacked; const char *sha256; };",
    "struct LanguageRoute { const char *code; const char *modelCode; int packIndex; };",
    f'inline constexpr char upstream[] = "https://raw.githubusercontent.com/dkaraush/tinyasr/{commit[1]}/models/";',
    "inline constexpr PackRecord desktopPacks[] = {",
]
for name, (zipped, unpacked, sha256) in packs.items():
    lines.append(f'    {{"{name}", {int(zipped)}, {int(unpacked)}, "{sha256}"}},')
lines += ["};", "inline constexpr LanguageRoute desktopLanguages[] = {"]
for code, (pack, model) in sorted(routes.items(), key=lambda item: item[0] != "en"):
    lines.append(f'    {{"{code}", "{model}", {list(packs).index(pack)}}},')
lines += ["};", ""]
Path(sys.argv[2]).write_text("\n".join(lines), encoding="utf-8")
