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

desktop = json.loads((site / "desktop-version.json").read_text(encoding="utf-8"))
desktop_version = desktop["version"]
desktop_tag = desktop["tag"]
cmake = (site.parent / "desktop" / "CMakeLists.txt").read_text(encoding="utf-8")
if (not re.fullmatch(r"(0|[1-9][0-9]{0,3})(\.(0|[1-9][0-9]{0,3})){2}", desktop_version)
    or desktop_tag != f"desktop-v{desktop_version}"
    or f"project(dewtype_desktop VERSION {desktop_version} LANGUAGES CXX)" not in cmake):
    raise SystemExit("Desktop manifest, release tag and application version disagree")

class DesktopDownloads(HTMLParser):
    def __init__(self):
        super().__init__()
        self.found = {}
    def handle_starttag(self, element, attrs):
        attrs = dict(attrs)
        for platform in ("windows", "linux"):
            if f"data-desktop-{platform}" in attrs:
                if element != "a" or platform in self.found:
                    raise SystemExit(f"Invalid desktop download element for {platform}")
                self.found[platform] = attrs.get("href")

desktop_links = DesktopDownloads()
desktop_links.feed((site / "index.html").read_text(encoding="utf-8"))
asset_root = f"{root}download/{desktop_tag}/Dewtype-Desktop-{desktop_version}"
if desktop_links.found != {
    "windows": f"{asset_root}-windows-x64.zip",
    "linux": f"{asset_root}-linux-arch-x86_64.tar.gz",
}:
    raise SystemExit("Desktop fallback download links do not match the manifest")
print(f"Desktop {desktop_tag} app version, manifest and both static downloads agree.")
