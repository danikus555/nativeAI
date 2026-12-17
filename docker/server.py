"""Private, single-owner Docker transport for the existing C++ CLI.
No shell, no model tools, no remote access. Deliberately not a public HTTP server.
"""
import hashlib
import hmac
import json
import os
from pathlib import Path
import secrets
import selectors
import signal
import subprocess
import threading
import time
from http.cookies import SimpleCookie
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

BASE = Path(__file__).resolve().parent
WORK = Path(os.environ.get("NATIVEAI_WORKSPACE", "/workspace"))
CLI = os.environ.get("NATIVEAI_CLI", "/usr/local/bin/nativeai")
MAX_BODY = 16384
MAX_OUTPUT = 1024 * 1024
ORIGIN = "http://127.0.0.1:8765"
TOKEN = secrets.token_urlsafe(32)
LOCK = threading.Lock()
COMMANDS = threading.BoundedSemaphore(2)
JOBS = {}
SHUTDOWN = threading.Event()


def models():
    result = {}
    for p in (WORK / "IN" / "MODELS").iterdir():
        name = p.name
        if p.suffix == ".gguf" and not p.is_symlink() and p.is_file() and len(name.encode("utf-8")) <= 255 and all(ord(c) >= 32 and ord(c) != 127 for c in name):
            result[hashlib.sha256(name.encode()).hexdigest()] = name
            if len(result) >= 256:
                break
    return result


def perform(args, timeout=15, cancel=None, update=None):
    """Bound each pipe, kill the owned process group on cancellation or deadline."""
    proc = subprocess.Popen([CLI, *args, "--workspace", str(WORK)], stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, stdin=subprocess.DEVNULL,
                            start_new_session=True)
    data = {"text": bytearray(), "log": bytearray()}
    stopped = False
    reason = None
    end = time.monotonic() + timeout
    try:
        with selectors.DefaultSelector() as sel:
            sel.register(proc.stdout, selectors.EVENT_READ, "text")
            sel.register(proc.stderr, selectors.EVENT_READ, "log")
            while sel.get_map() or proc.poll() is None:
                if SHUTDOWN.is_set() or (cancel and cancel.is_set()):
                    stopped, reason = True, "cancelled"
                    break
                if time.monotonic() >= end:
                    reason = "timeout"
                    break
                for key, _ in sel.select(0.1):
                    chunk = os.read(key.fileobj.fileno(), 8192)
                    if not chunk:
                        sel.unregister(key.fileobj)
                        continue
                    target = data[key.data]
                    if len(target) + len(chunk) > MAX_OUTPUT:
                        reason = "output_limit"
                        break
                    target.extend(chunk)
                if reason:
                    break
                if update:
                    update({k: bytes(v).decode("utf-8", "replace") for k, v in data.items()})
    finally:
        if proc.poll() is None or reason:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        proc.wait()
        proc.stdout.close()
        proc.stderr.close()
    return {"exit": proc.returncode, "stopped": stopped, "reason": reason,
            **{k: bytes(v).decode("utf-8", "replace") for k, v in data.items()}}


def number(body, name, default, low, high):
    value = body.get(name, default)
    if type(value) is not int or not low <= value <= high:
        raise ValueError(name)
    return value


def inference_args(body, inspect=False):
    if not isinstance(body, dict):
        raise ValueError("object required")
    allowed = {"model_id", "context"} if inspect else {"model_id", "context", "prompt", "max_output_tokens", "threads", "seed"}
    if set(body) - allowed:
        raise ValueError("unknown field")
    model_id = body.get("model_id")
    catalogue = models()
    if not isinstance(model_id, str) or model_id not in catalogue:
        raise ValueError("unknown model")
    context = number(body, "context", 2048, 128, 8192)
    args = ["inspect" if inspect else "run", "--model", catalogue[model_id], "--context", str(context), "--gpu-layers", "0"]
    if not inspect:
        prompt = body.get("prompt")
        tokens = number(body, "max_output_tokens", 256, 1, 2048)
        if not isinstance(prompt, str) or not prompt.strip() or "\0" in prompt or len(prompt.encode()) > 4000 or len(prompt.encode()) + tokens + 64 > context:
            raise ValueError("invalid prompt or context")
        args += ["--prompt", prompt, "--tokens", str(tokens)]
        if "threads" in body:
            args += ["--threads", str(number(body, "threads", 1, 1, 1024))]
        if "seed" in body:
            args += ["--seed", str(number(body, "seed", 0, 0, 4294967294))]
    return args


def worker(job, args):
    def update(data):
        with LOCK:
            job.update(data)
    try:
        result = perform(args, 600, job["cancel"], update)
    except Exception:
        result = {"exit": 1, "stopped": False, "reason": "engine_error", "text": "", "log": ""}
    with LOCK:
        job.update(result)
        job["state"] = "cancelled" if result["stopped"] else "completed" if result["exit"] == 0 and not result["reason"] else "failed"


def public_job(job):
    return {k: v for k, v in job.items() if k != "cancel"}


class Server(ThreadingHTTPServer):
    daemon_threads = True
    slots = threading.BoundedSemaphore(8)

    def process_request(self, request, address):
        if not self.slots.acquire(blocking=False):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, address)
        except Exception:
            self.slots.release()
            raise

    def process_request_thread(self, request, address):
        try:
            super().process_request_thread(request, address)
        finally:
            self.slots.release()


class Handler(BaseHTTPRequestHandler):
    def setup(self):
        super().setup()
        self.connection.settimeout(10)

    def log_message(self, *_):
        pass  # Never log credentials, prompts, paths or query strings.

    def send(self, code, payload, mime="application/json", cookie=False):
        body = json.dumps(payload, ensure_ascii=True).encode() if mime == "application/json" else payload
        self.send_response(code)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("X-Frame-Options", "DENY")
        self.send_header("Referrer-Policy", "no-referrer")
        if cookie:
            self.send_header("Set-Cookie", f"nativeai={TOKEN}; HttpOnly; SameSite=Strict; Path=/")
        self.end_headers()
        self.wfile.write(body)

    def error(self, code, message):
        self.send(code, {"code": code, "message": message})

    def authorized(self):
        bearer = self.headers.get("Authorization", "")
        if bearer.startswith("Bearer ") and hmac.compare_digest(bearer[7:].encode(), TOKEN.encode()):
            return True
        cookie = SimpleCookie()
        try:
            cookie.load(self.headers.get("Cookie", ""))
            return "nativeai" in cookie and hmac.compare_digest(cookie["nativeai"].value.encode(), TOKEN.encode())
        except Exception:
            return False

    def body(self):
        if self.headers.get("Transfer-Encoding") or self.headers.get_content_type() != "application/json":
            raise ValueError("JSON content required")
        lengths = self.headers.get_all("Content-Length", [])
        if len(lengths) != 1 or not lengths[0].isdigit():
            raise ValueError("invalid length")
        length = int(lengths[0])
        if length > MAX_BODY:
            raise OverflowError()
        return json.loads(self.rfile.read(length))

    def dispatch(self, method):
        if self.headers.get_all("Host") != ["127.0.0.1:8765"] or self.headers.get("Origin") not in (None, ORIGIN):
            return self.error(403, "host or origin rejected")
        if self.headers.get("Sec-Fetch-Site") not in (None, "same-origin", "none"):
            return self.error(403, "cross-site request rejected")
        if method == "GET" and self.path == "/":
            html = (BASE / "index.html").read_text().replace("default-src 'none';", "default-src 'none'; connect-src 'self';").replace("script-src 'unsafe-inline'", "script-src 'unsafe-inline' 'self'").replace("<script>\n", '<script src="/web-bridge.js"></script><script>\n', 1)
            return self.send(200, html.encode(), "text/html; charset=utf-8", cookie=True)
        if method == "GET" and self.path == "/web-bridge.js":
            return self.send(200, (BASE / "web-bridge.js").read_bytes(), "text/javascript; charset=utf-8")
        if not self.authorized():
            return self.error(401, "authentication required")
        if method != "GET" and self.headers.get("Origin") != ORIGIN and not hmac.compare_digest(self.headers.get("Authorization", "").encode(), ("Bearer " + TOKEN).encode()):
            return self.error(403, "origin required")
        if method == "GET" and self.path == "/v1/health":
            return self.send(200, {"status": "ready", "backend": "cpu"})
        if method == "GET" and self.path == "/v1/models":
            return self.send(200, [{"id": k, "name": v, "architecture": "unvalidated"} for k, v in models().items()])
        if self.path.startswith("/v1/jobs/"):
            with LOCK:
                job = JOBS.get(self.path.removeprefix("/v1/jobs/"))
                if not job:
                    return self.error(404, "unknown job")
                if method == "DELETE":
                    job["cancel"].set()
                elif method != "GET":
                    return self.error(405, "method not allowed")
                result = public_job(job)
            return self.send(202 if method == "DELETE" else 200, result)
        if method == "POST" and self.path == "/v1/inferences":
            args = inference_args(self.body())
            with LOCK:
                if any(j["state"] == "running" for j in JOBS.values()):
                    return self.error(409, "inference already running")
                JOBS.clear()
                job_id = secrets.token_hex(16)
                job = {"job_id": job_id, "state": "running", "text": "", "log": "", "cancel": threading.Event()}
                JOBS[job_id] = job
                response = public_job(job)
                threading.Thread(target=worker, args=(job, args), daemon=True).start()
            return self.send(202, response)
        args = None
        if method == "GET" and self.path in ("/v1/telemetry", "/v1/status"):
            args = ["telemetry" if self.path.endswith("telemetry") else "status"]
        if method == "POST" and self.path == "/v1/inspect":
            args = inference_args(self.body(), True)
        if method == "POST" and self.path == "/v1/reserve":
            body = self.body()
            if not isinstance(body, dict) or set(body) != {"percent"}:
                raise ValueError("invalid reserve")
            args = ["set-reserve", "--percent", str(number(body, "percent", 25, 25, 90))]
        if args:
            if not COMMANDS.acquire(blocking=False):
                return self.error(429, "busy")
            try:
                with LOCK:
                    if args[0] == "set-reserve" and any(j["state"] == "running" for j in JOBS.values()):
                        return self.error(409, "inference running")
                    # Serialize reserve mutation with inference submission.
                    if args[0] == "set-reserve":
                        result = perform(args)
                    else:
                        result = None
                if result is None:
                    result = perform(args)
                return self.send(200, result)
            finally:
                COMMANDS.release()
        return self.error(404, "not implemented")

    def handle_method(self, method):
        try:
            self.dispatch(method)
        except OverflowError:
            self.error(413, "request too large")
        except (ValueError, UnicodeError, TypeError):
            self.error(422, "invalid request")
        except (BrokenPipeError, ConnectionResetError, TimeoutError):
            pass
        except Exception:
            self.error(500, "internal service error")

    def do_GET(self):
        self.handle_method("GET")

    def do_POST(self):
        self.handle_method("POST")

    def do_DELETE(self):
        self.handle_method("DELETE")


def main():
    result = perform(["start"])
    if result["exit"] != 0:
        raise SystemExit("NativeAI workspace initialization failed")
    secret = Path("/run/nativeai/token")
    fd = os.open(secret, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "w") as f:
        f.write(TOKEN)
    server = Server(("0.0.0.0", 8765), Handler)
    def stop(*_):
        SHUTDOWN.set()
        threading.Thread(target=server.shutdown, daemon=True).start()
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    print("NativeAI ready at http://127.0.0.1:8765", flush=True)
    try:
        server.serve_forever()
    finally:
        SHUTDOWN.set()
        server.server_close()
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            with LOCK:
                if not any(j["state"] == "running" for j in JOBS.values()):
                    break
            time.sleep(0.1)


if __name__ == "__main__":
    main()
