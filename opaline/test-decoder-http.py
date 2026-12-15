#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""An isolated loopback byte-range server, including ignored and slow ranges."""
import http.server
import os
from pathlib import Path
import re
import subprocess
import sys
import threading
import time

clips = {"/clip": Path("av.mp4").read_bytes(), "/hd": Path("hd.mp4").read_bytes()}
requests = []
hd_ranges = []
slow = threading.Event()


class Fixture(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def handle(self):
        try:
            super().handle()
        except (BrokenPipeError, ConnectionResetError):
            pass  # A cancelled prefetch can close a keep-alive connection.

    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path == "/slow":
            slow.set()
            time.sleep(4)
            return
        if self.path == "/escape":
            self.send_response(302)
            self.send_header("Location", "http://example.invalid/blocked")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if self.path == "/broken":
            self.send_response(206)
            self.send_header("Content-Range", "bytes 7-9/100")
            self.send_header("Content-Length", "3")
            self.end_headers()
            self.wfile.write(b"bad")
            return
        assert self.path in clips
        sample = clips[self.path]
        match = re.fullmatch(r"bytes=(\d+)-(\d+)", self.headers["Range"])
        assert match
        start, end = map(int, match.groups())
        end = min(end, len(sample) - 1)
        limit = 384 if self.path == "/hd" else 192
        assert 0 <= start <= end < start + limit * 1024
        if self.path == "/hd":
            hd_ranges.append(end - start + 1)
        else:
            requests.append((start, end))
        self.send_response(206)
        self.send_header("Content-Length", str(end - start + 1))
        self.send_header("Content-Range", f"bytes {start}-{end}/{len(sample)}")
        self.end_headers()
        try:
            for at in range(start, end + 1, 8192):
                self.wfile.write(sample[at : min(at + 8192, end + 1)])
                time.sleep(0.002 if self.path == "/hd" else 0.015)
        except (BrokenPipeError, ConnectionResetError):
            pass


with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        env = dict(os.environ, OPALINE_TEST_BASE=f"http://127.0.0.1:{server.server_port}")
        subprocess.run(sys.argv[1:] + ["http"], env=env, timeout=32, check=True)
        assert slow.is_set() and 2 <= len(requests) < 32
        assert 192 * 1024 < max(hd_ranges) <= 384 * 1024 and len(hd_ranges) < 20
        print("PASS larger read-ahead only on HD", max(hd_ranges))
        print("PASS bounded ranges, rejected redirects, invalid offsets and slow cancellation", len(requests))
    finally:
        server.shutdown()
