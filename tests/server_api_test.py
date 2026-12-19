"""HTTP tests for the native `nativeai serve` service with a fixture CLI.
Developer test only; no inference claim. Usage: python3 tests/server_api_test.py build/nativeai"""
import http.client
import json
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile
import time
import unittest

BINARY = None


class NativeServerTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        path = Path(cls.tmp.name)
        (path / "IN/MODELS").mkdir(parents=True)
        (path / "SETTINGS").mkdir()
        (path / "IN/MODELS/model.gguf").touch()
        (path / "IN/MODELS/notes.txt").touch()
        (path / "IN/MODELS/linked.gguf").symlink_to("model.gguf")
        fixture = path / "fixture-cli"
        fixture.write_text("#!/bin/sh\nif [ \"$1\" = run ]; then printf hello; sleep 2; printf world; "
                           "elif [ \"$1\" = status ]; then printf 'status \\303\\251'; printf diag >&2; "
                           "else printf fixture; fi\n")
        fixture.chmod(0o700)
        cls.workspace = path
        cls.proc = subprocess.Popen([BINARY, "serve", "--port", "0", "--workspace", str(path), "--cli", str(fixture)],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        line = cls.proc.stdout.readline()
        match = re.search(r"http://127\.0\.0\.1:(\d+)/", line)
        if not match:
            cls.proc.kill()
            raise RuntimeError("server did not start: " + line + cls.proc.stderr.read())
        cls.port = int(match.group(1))
        cls.host = "127.0.0.1:%d" % cls.port
        cls.token = (path / "SETTINGS/api-token").read_text().strip()

    @classmethod
    def tearDownClass(cls):
        cls.proc.send_signal(signal.SIGINT)
        try:
            cls.proc.wait(timeout=10)
        finally:
            cls.proc.stdout.close()
            cls.proc.stderr.close()
        cls.tmp.cleanup()

    def req(self, method, path, body=None, auth=True, host=None, extra=None, raw=None):
        headers = {"Host": host or self.host}
        if auth:
            headers["Authorization"] = "Bearer " + self.token
        if body is not None:
            headers["Content-Type"] = "application/json"
            body = json.dumps(body)
        if raw is not None:
            headers["Content-Type"] = "application/json"
            body = raw
        headers.update(extra or {})
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        try:
            conn.request(method, path, body, headers)
            response = conn.getresponse()
            data = response.read()
            if response.getheader("Content-Type") == "application/json":
                data = json.loads(data)
            return response.status, data, response
        finally:
            conn.close()

    def test_host_origin_and_auth(self):
        self.assertEqual(self.req("GET", "/v1/health", auth=False)[0], 401)
        self.assertEqual(self.req("GET", "/v1/health", host="evil.example")[0], 403)
        self.assertEqual(self.req("GET", "/v1/health", extra={"Origin": "http://evil.example"})[0], 403)
        self.assertEqual(self.req("GET", "/v1/health", extra={"Sec-Fetch-Site": "cross-site"})[0], 403)
        self.assertEqual(self.req("GET", "/v1/health", extra={"Authorization": "Bearer wrong"}, auth=False)[0], 401)
        code, data, _ = self.req("GET", "/v1/health")
        self.assertEqual((code, data["transport"]), (200, "native"))
        # Cookie works for reads but mutations need the page origin or the bearer token.
        cookie = {"Cookie": "other=1; nativeai=" + self.token}
        self.assertEqual(self.req("GET", "/v1/health", auth=False, extra=cookie)[0], 200)
        self.assertEqual(self.req("POST", "/v1/reserve", {"percent": 25}, auth=False, extra=cookie)[0], 403)
        same_origin = dict(cookie, Origin="http://" + self.host)
        self.assertEqual(self.req("POST", "/v1/reserve", {"percent": 25}, auth=False, extra=same_origin)[0], 200)

    def test_ui_and_cookie(self):
        code, html, response = self.req("GET", "/", auth=False)
        self.assertEqual(code, 200)
        self.assertIn(b'<script src="/web-bridge.js"></script>', html)
        self.assertIn(b"connect-src 'self'", html)
        self.assertIn("HttpOnly; SameSite=Strict", response.getheader("Set-Cookie"))
        self.assertEqual(response.getheader("X-Frame-Options"), "DENY")
        self.assertEqual(self.req("GET", "/web-bridge.js", auth=False)[0], 200)

    def test_models_and_input_validation(self):
        code, data, _ = self.req("GET", "/v1/models")
        self.assertEqual(code, 200)
        self.assertEqual([x["name"] for x in data], ["model.gguf"])  # no symlinks, no other extensions
        model = data[0]["id"]
        self.assertEqual(len(model), 64)
        self.assertEqual(self.req("POST", "/v1/inferences", {"model_id": "../model.gguf", "prompt": "foo"})[0], 422)
        self.assertEqual(self.req("POST", "/v1/inferences", {"prompt": "x" * 20000})[0], 413)
        self.assertEqual(self.req("POST", "/v1/inferences", {"model_id": model, "prompt": "  \n "})[0], 422)
        self.assertEqual(self.req("POST", "/v1/inferences", {"model_id": model, "prompt": "x", "extra": 1})[0], 422)
        self.assertEqual(self.req("POST", "/v1/inferences", {"model_id": model, "prompt": "x", "threads": True})[0], 422)
        self.assertEqual(self.req("POST", "/v1/inferences", raw='{"model_id":1')[0], 422)
        self.assertEqual(self.req("POST", "/v1/inferences", {"model_id": model, "prompt": "x", "gpu_layers": 258})[0], 422)
        self.assertEqual(self.req("POST", "/v1/inspect", {"model_id": model, "gpu_layers": -1})[0], 422)
        self.assertEqual(self.req("POST", "/v1/reserve", {"percent": 9})[0], 422)
        self.assertEqual(self.req("GET", "/v1/unknown")[0], 404)

    def test_command_result_is_utf8_json(self):
        code, data, _ = self.req("GET", "/v1/status")
        self.assertEqual(code, 200)
        self.assertEqual((data["exit"], data["text"], data["log"], data["reason"]), (0, "status \u00e9", "diag", None))
        code, data, _ = self.req("POST", "/v1/inspect", {"model_id": self.req("GET", "/v1/models")[1][0]["id"]})
        self.assertEqual((code, data["text"]), (200, "fixture"))

    def test_singleflight_cancel_and_completion(self):
        model = self.req("GET", "/v1/models")[1][0]["id"]
        request = {"model_id": model, "prompt": "hello", "seed": 0}
        code, job, _ = self.req("POST", "/v1/inferences", request)
        self.assertEqual(code, 202)
        path = "/v1/jobs/" + job["job_id"]
        self.assertEqual(self.req("POST", "/v1/inferences", request)[0], 409)
        self.assertEqual(self.req("POST", "/v1/reserve", {"percent": 30})[0], 409)
        self.assertEqual(self.req("DELETE", path)[0], 202)
        result = self.wait(path, "cancelled")
        self.assertTrue(result["stopped"])
        code, job, _ = self.req("POST", "/v1/inferences", request)
        self.assertEqual(code, 202)
        result = self.wait("/v1/jobs/" + job["job_id"], "completed")
        self.assertEqual((result["text"], result["exit"]), ("helloworld", 0))
        self.assertEqual(self.req("GET", path)[0], 404)  # previous job is forgotten

    def wait(self, path, state):
        for _ in range(100):
            result = self.req("GET", path)[1]
            if result["state"] != "running":
                self.assertEqual(result["state"], state)
                return result
            time.sleep(.05)
        self.fail("job did not terminate")


if __name__ == "__main__":
    BINARY = sys.argv.pop(1) if len(sys.argv) > 1 else str(Path(__file__).resolve().parents[1] / "build/nativeai")
    unittest.main()
