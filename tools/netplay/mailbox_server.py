"""A stand-in for ntfy (https://ntfy.sh), the room's mailbox (src/netplay/mailbox.h), for tools/netplay/test_room_code.py:
just the two calls the mailbox makes, over plain HTTP on this machine.

    POST /<topic>                      stores the body as a note on the topic
    GET  /<topic>/json?since=all       an "open" line, the topic's notes so far, then each new one as it comes, one JSON
                                       object a line (as ntfy's), and a keepalive line every --keepalive seconds
    GET  /<topic>/json?poll=1&...      the topic's notes so far, then the end (as ntfy's poll=1: what a page reads)
Every answer allows any origin (CORS, as ntfy's), so a page served from elsewhere can use it.

    python3 -I mailbox_server.py [--host 127.0.0.1] [--port 0] [--keepalive 5] [--log FILE]

Prints "mailbox_server: http://<host>:<port>" when it listens. --log writes one JSON line per POST it took
({"topic", "body", "headers"}), so a test can check what a server is really sent.
"""
import argparse
import json
import secrets
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

lock = threading.Condition()
topics = {}  # topic -> [note dict]
log_file = None
keepalive_s = 5.0


def note(topic, message):
    return {"id": secrets.token_hex(6), "time": int(time.time()), "event": "message", "topic": topic,
            "message": message}


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"  # a stream is read until the server closes it

    def log_message(self, fmt, *args):
        pass

    def end_headers(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        super().end_headers()

    def do_OPTIONS(self):  # a page's preflight
        self.send_response(204)
        self.send_header("Access-Control-Allow-Methods", "GET, POST")
        self.send_header("Access-Control-Allow-Headers", "*")
        self.send_header("Content-Length", "0")
        self.end_headers()

    def topic(self):
        path = self.path.split("?", 1)[0].strip("/")
        return path

    def do_POST(self):
        topic = self.topic()
        n = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(n).decode("utf-8", "replace") if n else ""
        if not topic or "/" in topic or len(body) > 4096:
            self.send_error(400)
            return
        m = note(topic, body)
        with lock:
            topics.setdefault(topic, []).append(m)
            if log_file:
                log_file.write(json.dumps({"topic": topic, "body": body, "headers": dict(self.headers)}) + "\n")
                log_file.flush()
            lock.notify_all()
        out = json.dumps(m).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(out)))
        self.end_headers()
        self.wfile.write(out)

    def do_GET(self):
        parts = self.topic().split("/")
        if len(parts) != 2 or parts[1] != "json":
            self.send_error(404)
            return
        topic = parts[0]
        if "poll=1" in self.path.split("?", 1)[-1].split("&"):
            with lock:
                notes = list(topics.get(topic, []))
            out = "".join(json.dumps(m, separators=(",", ":")) + "\n" for m in notes).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/x-ndjson; charset=utf-8")
            self.send_header("Content-Length", str(len(out)))
            self.end_headers()
            self.wfile.write(out)
            return
        self.send_response(200)
        self.send_header("Content-Type", "application/x-ndjson; charset=utf-8")
        self.end_headers()

        def line(obj):
            self.wfile.write((json.dumps(obj, separators=(",", ":")) + "\n").encode())
            self.wfile.flush()

        try:
            line({"id": secrets.token_hex(6), "time": int(time.time()), "event": "open", "topic": topic})
            sent = 0
            while True:
                with lock:
                    notes = topics.get(topic, [])
                    if sent == len(notes):
                        lock.wait(keepalive_s)
                        notes = topics.get(topic, [])
                    new = notes[sent:]
                    sent = len(notes)
                for m in new:
                    line(m)
                if not new:
                    line({"id": secrets.token_hex(6), "time": int(time.time()), "event": "keepalive", "topic": topic})
        except (ConnectionError, OSError):
            pass


def main():
    global log_file, keepalive_s
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--keepalive", type=float, default=5.0)
    ap.add_argument("--log")
    a = ap.parse_args()
    keepalive_s = a.keepalive
    if a.log:
        log_file = open(a.log, "a", encoding="utf-8")
    server = ThreadingHTTPServer((a.host, a.port), Handler)
    server.daemon_threads = True
    print(f"mailbox_server: http://{a.host}:{server.server_address[1]}", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    sys.exit(main())
