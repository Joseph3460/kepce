#!/usr/bin/env python3
"""Hata üretebilen yerel HTTP sunucusu. Seçenekler için plandaki 4. göreve bakın.

Boş bir portta açılır, portu yazar ve stdin kapanınca çıkar.
"""
import json
import os
import socket
import sys
import threading
import time
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qsl, urlsplit

lock = threading.Lock()
overrides = {}
requests = []
active = Counter()
drops = Counter()

BLOCK = 65536
BASE = bytes((i * 31 + (i >> 8) * 17) & 0xFF for i in range(BLOCK))
TABLES = [bytes((v + add) & 0xFF for v in range(256)) for add in range(256)]


def body(begin, end, seed):
    """[begin, end) baytları; tek 64 KiB blok içinde kalmalı."""
    block = begin // BLOCK
    return BASE[begin - block * BLOCK:end - block * BLOCK].translate(TABLES[(block * 13 + seed) & 0xFF])


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def reply(self, status, headers=(), content=b""):
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(content)))
        self.end_headers()
        self.wfile.write(content)

    def do_POST(self):
        if urlsplit(self.path).path == "/file.bin":
            self.rfile.read(int(self.headers.get("Content-Length", 0)))
            return self.do_GET()
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        with lock:
            overrides.update(parse_qsl(urlsplit(self.path).query, keep_blank_values=True))
        self.reply(204)

    def do_GET(self):
        url = urlsplit(self.path)
        if url.path == "/log":
            with lock:
                content = json.dumps(requests).encode()
            return self.reply(200, content=content)
        key = self.path
        with lock:
            options = dict(parse_qsl(url.query, keep_blank_values=True)) | overrides
            active[key] += 1
            entry = {"headers": {k.lower(): v for k, v in self.headers.items()}, "path": self.path,
                     "active": active[key], "status": 0, "sent": 0, "time": time.monotonic()}
            requests.append(entry)
        try:
            self.serve(options, entry, key)
        except (BrokenPipeError, ConnectionResetError):
            self.close_connection = True
        finally:
            with lock:
                active[key] -= 1

    def serve(self, o, entry, key):
        def simple(status, headers=()):
            entry["status"] = status
            self.reply(status, headers)

        if "redirect" in o:
            return simple(302, [("Location", o["redirect"])])
        if "status" in o:
            return simple(int(o["status"]))
        if "max_conn" in o and entry["active"] > int(o["max_conn"]):
            status = int(o["over_status"])
            return simple(status, [("Retry-After", "1")] if status == 429 else [])

        source = open(o["file"], "rb") if "file" in o else None  # üretilen veri yerine gerçek dosya
        size, seed = os.path.getsize(o["file"]) if source else int(o.get("size", 1000)), int(o.get("seed", 0))
        begin, end, status = 0, size, 200
        headers = [(name, o[k]) for name, k in
                   (("Set-Cookie", "setcookie"), ("ETag", "etag"), ("Content-Type", "type"), ("Last-Modified", "modified"), ("Content-Disposition", "cd")) if k in o]
        wanted = self.headers.get("Range")
        condition = self.headers.get("If-Range")
        if "ignore_if_range" not in o and condition and (condition.startswith("W/") or condition not in (o.get("etag"), o.get("modified"))):
            wanted = None
        if wanted and o.get("range", "1") == "1" and "nolength" not in o:
            first, last = wanted.removeprefix("bytes=").split("-")
            begin = int(first)
            if begin >= size:
                if size or "empty416" in o:
                    return simple(416, [("Content-Range", f"bytes */{size}")])
            else:
                end = min(int(last) + 1, size) if last else size
                status = 206
                shift = 1 if "bad_range" in o else 0
                headers.append(("Content-Range", f"bytes {begin + shift}-{end - 1 + shift}/{size + shift}"))

        if "empty206" in o and status == 206:
            end = begin
        entry["status"] = status
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, value)
        chunked = "nolength" in o
        self.send_header(*(("Transfer-Encoding", "chunked") if chunked else ("Content-Length", str(end - begin))))
        self.end_headers()

        drop_at = None
        if "drop_after" in o:
            with lock:
                if drops[key] < int(o.get("drop_times", 10**9)):
                    drops[key] += 1
                    drop_at = begin + int(o["drop_after"])
        rate = int(o.get("rate", 0))
        started = time.monotonic()
        step = min(BLOCK, max(1024, rate // 50)) if rate else BLOCK
        at = begin
        while at < end:
            stop = min(end, at + step, (at // BLOCK + 1) * BLOCK)
            if drop_at is not None:
                stop = min(stop, drop_at)
                if at >= drop_at:
                    self.close_connection = True
                    self.connection.shutdown(socket.SHUT_RDWR)
                    return
            if source:
                source.seek(at)
            data = source.read(stop - at) if source else body(at, stop, seed)
            self.wfile.write(b"%x\r\n%b\r\n" % (len(data), data) if chunked else data)
            entry["sent"] += len(data)
            at = stop
            if "lag" in o:
                time.sleep(float(o["lag"]))
            elif rate:
                time.sleep(max(0.0, started + (at - begin) / rate - time.monotonic()))
        if chunked:
            self.wfile.write(b"0\r\n\r\n")


class Server(ThreadingHTTPServer):
    daemon_threads = True
    request_queue_size = 128

    def handle_error(self, request, client_address):
        if not isinstance(sys.exception(), ConnectionError):
            super().handle_error(request, client_address)


server = Server(("127.0.0.1", 0), Handler)
threading.Thread(target=server.serve_forever, daemon=True).start()
print(server.server_port, flush=True)
sys.stdin.read()
os._exit(0)
