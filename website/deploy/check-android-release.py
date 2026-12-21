#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fail if the no-JavaScript landing page does not match its Android version manifest."""
from html.parser import HTMLParser
import json
from pathlib import Path
import re

site = Path(__file__).resolve().parents[1]
release = json.loads((site / "version.json").read_text(encoding="utf-8"))
version = release["version"]
tag = release["tag"]
if not re.fullmatch(r"\d+\.\d+\.\d+", version) or tag != f"v{version}":
    raise SystemExit("Android version and tag conflict")
root = "https://github.com/PouryaFA81/Dewtype/releases/"
filename = f"dewtype-{tag}.apk"

class Downloads(HTMLParser):
    captures = {"data-version", "data-android-filename"}
    def __init__(self):
        super().__init__()
        self.counts = {key: 0 for key in self.captures}
        self.counts.update({"data-android-download": 0, "data-android-release": 0})
        self.active = None

    def handle_starttag(self, element, attrs):
        attrs = dict(attrs)
        for key, value in {
            "data-android-download": f"{root}download/{tag}/{filename}",
            "data-android-release": f"{root}tag/{tag}",
        }.items():
            if key in attrs:
                if element != "a" or attrs.get("href") != value:
                    raise SystemExit(f"Wrong Android static fallback at line {self.getpos()[0]}: {key}")
                self.counts[key] += 1
        for key in self.captures & attrs.keys():
            self.active = (key, element, [])

    def handle_data(self, data):
        if self.active:
            self.active[2].append(data)

    def handle_endtag(self, element):
        if self.active and self.active[1] == element:
            key, _, pieces = self.active
            if "".join(pieces).strip() != (tag if key == "data-version" else filename):
                raise SystemExit(f"Stale Android label at line {self.getpos()[0]}: {key}")
            self.counts[key] += 1
            self.active = None

document = Downloads()
document.feed((site / "index.html").read_text(encoding="utf-8"))
if not all(document.counts.values()):
    raise SystemExit(f"Missing Android fallback markings: {document.counts}")
print(f"Android {tag} static labels, package name, release notes, and signed download agree.")
