#!/usr/bin/env python3
"""Local, read-only Validation planner; independent of managed device services.

This deliberately does not import the guarded GS-117 controller or expose its
routes. The existing managed portal stays at 18791 with unchanged authority.
"""
from __future__ import annotations

import hashlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import subprocess
from urllib.parse import urlsplit

import gs180_validation_plan as planner

ROOT = Path(__file__).resolve().parents[3]
PAGE = Path(__file__).with_name("gs180_local_validation_portal.html")
HOST = "127.0.0.1"
PORT = 18792
CSP = ("default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
       "connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'")


class Handler(BaseHTTPRequestHandler):
    def setup(self):
        super().setup()
        self.connection.settimeout(10)

    def log_message(self, *_args):
        # Do not persist source paths or query strings in HTTP access logs.
        return

    def allowed(self):
        host = f"{HOST}:{self.server.server_port}"
        origins = self.headers.get_all("Origin", [])
        sites = self.headers.get_all("Sec-Fetch-Site", [])
        return (self.headers.get_all("Host", []) == [host]
                and origins in ([], [f"http://{host}"])
                and sites in ([], ["same-origin"], ["none"]))

    def respond(self, status, body, content_type="application/json; charset=utf-8"):
        try:
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("X-Frame-Options", "DENY")
            self.send_header("Referrer-Policy", "no-referrer")
            self.send_header("Content-Security-Policy", CSP)
            self.send_header("X-GS180-Local-Portal-Source", self.server.source_sha256)
            self.send_header("Connection", "close")
            self.end_headers()
            if self.command != "HEAD":
                self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError, TimeoutError):
            # A browser closing or refreshing a tab is not a validation failure.
            pass
        finally:
            self.close_connection = True

    def reply(self, status, payload):
        self.respond(status, json.dumps(payload, ensure_ascii=True).encode())

    def do_HEAD(self):
        if not self.allowed():
            self.reply(403, {"error": "invalid_host_or_origin"})
        elif self.path == "/":
            self.respond(200, self.server.page, "text/html; charset=utf-8")
        else:
            self.reply(405, {"error": "head_not_supported"})

    def do_GET(self):
        if not self.allowed():
            self.reply(403, {"error": "invalid_host_or_origin"})
            return
        try:
            route = urlsplit(self.path)
        except ValueError:
            self.reply(400, {"error": "invalid_request"})
            return
        if route.scheme or route.netloc or route.fragment or len(self.path) > 16384:
            self.reply(400, {"error": "invalid_request"})
            return
        if self.path == "/":
            self.respond(200, self.server.page, "text/html; charset=utf-8")
        elif self.path == "/api/validation/catalogue":
            try:
                self.reply(200, planner.catalogue(self.server.repository_root))
            except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError):
                self.reply(503, {"error": "Canonical validation catalogue unavailable."})
        elif route.path == "/api/validation/plan":
            try:
                self.reply(200, planner.preview(self.server.repository_root, self.path))
            except ValueError as error:
                self.reply(400, {"error": str(error)})
            except (OSError, KeyError, TypeError, subprocess.SubprocessError):
                self.reply(503, {"error": "Validation plan unavailable; inspect canonical source and registry."})
        else:
            self.reply(404, {"error": "unknown_read_only_route"})

    def reject_write(self):
        if not self.allowed():
            self.reply(403, {"error": "invalid_host_or_origin"})
        else:
            self.reply(405, {"error": "local_planner_is_read_only"})

    do_POST = do_PUT = do_PATCH = do_DELETE = do_OPTIONS = reject_write


def make_server(root=ROOT, port=PORT):
    # Fixed IPv4 loopback. Port injection is for offline HTTP tests only.
    # No alternate address, root selection or network authority from requests.
    page = PAGE.read_bytes()
    # Hash the actual served HTML, server implementation and shared planner
    # adapter. This is a UI source identifier, not a validation receipt.
    digest = hashlib.sha256()
    for path in (Path(__file__), PAGE, Path(planner.__file__)):
        digest.update(path.name.encode() + b"\0" + path.read_bytes() + b"\0")
    server = HTTPServer((HOST, port), Handler)
    server.repository_root = Path(root)
    server.page = page
    server.source_sha256 = digest.hexdigest()
    return server


def main():
    with make_server() as server:
        print(f"Local read-only Validation planner: http://{HOST}:{PORT}/", flush=True)
        print("Managed Engineering portal unchanged; no test/build/device execution.", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
