"""The browser builds' link end to end: netplay_web_link.html (src/netplay/test/web_link.cpp, built with Emscripten) in
a headless Chrome or Edge, where a host and its guests find each other by room code through the room's mailbox (a
stand-in for ntfy, mailbox_server.py, here on another port so its CORS is tested too), connect over real WebRTC data
channels and play matches in step. The page's own checks:

    two      a host and one guest by code: the guest's offer reaches the host and its answer comes back, the channel
             opens, and both play the match with no mismatch
    three    a host and two guests: the guests' pads go through the host (a page can't reach the other guest by
             address), and all three play the match with no mismatch
    nocode   a good code nobody hosts: the guest gives up saying no room has that code
    nobox    with no MPNET_MAILBOX a page has no mailbox and so no room codes, and says so
    buildid  the page reads the build id its linker stamped it with, for the game check

    python -I tools/netplay/test_web_link.py --build <the Emscripten build of src/netplay> [--browser PATH] [--keep]
    python -I tools/netplay/test_web_link.py --build ... --real [--mailbox URL]   the public STUN servers, and a real
                                                                              mailbox if given (one that takes pages)

No STUN server is asked (MPNET_STUN=off) but with --real: the pages are on one machine, so the browsers' own addresses
do. Exit code 0 when all pass.
"""
import argparse
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))


def find_browser(arg):
    if arg:
        return arg
    if os.environ.get("CHROME"):
        return os.environ["CHROME"]
    for name in ("google-chrome", "google-chrome-stable", "chromium", "chromium-browser", "chrome", "msedge"):
        p = shutil.which(name)
        if p:
            return p
    for p in (r"C:\Program Files\Google\Chrome\Application\chrome.exe",
              os.path.expandvars(r"%LOCALAPPDATA%\Google\Chrome\Application\chrome.exe"),
              r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
              r"C:\Program Files\Microsoft\Edge\Application\msedge.exe"):
        if os.path.isfile(p):
            return p
    sys.exit("test_web_link: no Chrome or Edge found (give --browser)")


def page_server(root, results):
    """Serves the build with the headers a page with threads needs (SharedArrayBuffer), and takes POST /result."""

    class Handler(SimpleHTTPRequestHandler):
        def __init__(self, *a, **k):
            super().__init__(*a, directory=root, **k)

        def end_headers(self):
            self.send_header("Cross-Origin-Opener-Policy", "same-origin")
            self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
            self.send_header("Cache-Control", "no-store")
            super().end_headers()

        def do_POST(self):
            body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode("utf-8", "replace")
            self.send_response(204)
            self.send_header("Content-Length", "0")
            self.end_headers()
            if self.path == "/result":
                results.append(body)

        def log_message(self, *a):
            pass

    SimpleHTTPRequestHandler.extensions_map[".wasm"] = "application/wasm"
    s = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    return s


def stop(proc):
    """The browser and its children, by its PID."""
    if proc.poll() is not None:
        return
    if os.name == "nt":
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(proc.pid)], capture_output=True)
    else:
        os.killpg(proc.pid, signal.SIGTERM)
    try:
        proc.wait(10)
    except subprocess.TimeoutExpired:
        proc.kill()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", required=True, help="the directory with netplay_web_link.html/.js/.wasm")
    ap.add_argument("--browser")
    ap.add_argument("--timeout", type=float, default=240)
    ap.add_argument("--keep", action="store_true", help="keep the browser's profile and log")
    ap.add_argument("--real", action="store_true", help="the public STUN servers")
    ap.add_argument("--mailbox", help="a real mailbox in place of the stand-in (a page has none by default)")
    a = ap.parse_args()
    if not os.path.isfile(os.path.join(a.build, "netplay_web_link.html")):
        sys.exit(f"test_web_link: no netplay_web_link.html in {a.build}")
    browser = find_browser(a.browser)

    work = tempfile.mkdtemp(prefix="web_link_")
    mailbox = subprocess.Popen([sys.executable, "-I", os.path.join(HERE, "mailbox_server.py"), "--keepalive", "2"],
                               stdout=subprocess.PIPE, text=True)
    mailbox_url = mailbox.stdout.readline().strip().split(" ", 1)[1]
    results = []
    pages = page_server(a.build, results)
    url = f"http://127.0.0.1:{pages.server_address[1]}/netplay_web_link.html"
    url += f"?MPNET_MAILBOX={a.mailbox or mailbox_url}" + ("" if a.real else "&MPNET_STUN=off")
    log_path = os.path.join(work, "browser.log")
    log = open(log_path, "w", encoding="utf-8", errors="replace")
    args = [browser, "--headless=new", "--mute-audio", f"--user-data-dir={os.path.join(work, 'profile')}",
            "--no-first-run", "--no-default-browser-check", "--disable-extensions",
            # the browsers' own addresses as they are, not hidden behind mDNS names: they are all on this machine
            "--disable-features=WebRtcHideLocalIpsWithMdns",
            "--enable-logging=stderr", "--v=0"]
    if os.name != "nt" and hasattr(os, "geteuid") and os.geteuid() == 0:
        args.append("--no-sandbox")
    args.append(url)
    print(f"test_web_link: {os.path.basename(browser)} on {url}", flush=True)
    proc = subprocess.Popen(args, stdout=log, stderr=subprocess.STDOUT, start_new_session=(os.name != "nt"))
    start = time.time()
    try:
        while not results and time.time() - start < a.timeout and proc.poll() is None:
            time.sleep(0.5)
    finally:
        stop(proc)
        mailbox.terminate()
        pages.shutdown()
        log.close()

    ok = False
    if results:
        text = results[0]
        print(text, end="" if text.endswith("\n") else "\n")
        ok = text.rstrip().splitlines()[-1:] == ["all passed"]
    else:
        print(f"test_web_link: no result from the page in {time.time() - start:.0f} s"
              + ("" if proc.returncode is None else f" (the browser ended, code {proc.returncode})"))
    if not ok or a.keep:
        with open(log_path, encoding="utf-8", errors="replace") as f:
            lines = [l for l in f if "CONSOLE" in l or "ERROR" in l]
        print("test_web_link: the browser's console:\n" + "".join(lines[-80:]))
    if a.keep:
        print(f"test_web_link: kept {work}")
    else:
        shutil.rmtree(work, ignore_errors=True)
    print("test_web_link: " + ("all passed" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
