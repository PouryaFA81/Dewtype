#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""One loopback-only synthetic response for GUI integration. Never supply real audio."""
import argparse
import json
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("directory", type=Path)
parser.add_argument("--failure", action="store_true")
parser.add_argument("--cleanup", choices=["success", "failure"])
args = parser.parse_args()

class SyntheticSTT(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_POST(self):
        size = int(self.headers.get("Content-Length", "0"))
        if not 0 < size < 32000 * 60 + 5000:
            self.send_error(400)
            return
        body = self.rfile.read(size)
        if self.path == "/v1/chat/completions" and args.cleanup:
            payload = json.loads(body)
            content = payload["messages"][-1]["content"]
            if payload["model"] != "synthetic-cleanup" or "synthetic remote" not in content.lower():
                self.send_error(400)
                return
            (args.directory / "cleanup-received").write_text("validated text-only cleanup\n")
            self.emit_json(503 if args.cleanup == "failure" else 200,
                           {"choices": [{"message": {"content": "Synthetic cleanup worked."}}]})
            return
        if (self.path != "/v1/audio/transcriptions" or b"RIFF" not in body
                or b"Dewtype, Library" not in body or b"synthetic-qa" not in body):
            self.send_error(400)
            return
        (args.directory / "received").write_text("validated synthetic multipart and dictionary\n")
        self.emit_json(503 if args.failure else 200, {"text": "Library synthetic remote transcript."})

    def emit_json(self, status, payload):
        data = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

with HTTPServer(("127.0.0.1", 0), SyntheticSTT) as mock:
    mock.timeout = 15
    (args.directory / "port").write_text(str(mock.server_port))
    mock.handle_request()
    if args.cleanup and not args.failure:
        mock.handle_request()
