"""Local actual HTTP tests with fixture CLI; no Docker or inference claim."""
import http.client
import importlib.util
import json
from pathlib import Path
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("gateway", ROOT / "docker/server.py")
gateway = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gateway)


class ApiTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        path = Path(cls.tmp.name)
        gateway.WORK = path
        gateway.BASE = path
        (path / "index.html").write_text("<script>\n</script>")
        (path / "web-bridge.js").write_text("// fixture")
        (path / "IN/MODELS").mkdir(parents=True)
        (path / "IN/MODELS/model.gguf").touch()
        (path / "IN/MODELS/linked.gguf").symlink_to("model.gguf")
        fixture = path / "nativeai"
        fixture.write_text("#!/bin/sh\nif [ \"$1\" = run ]; then printf hello; sleep 2; printf world; else printf fixture; fi\n")
        fixture.chmod(0o700)
        gateway.CLI = str(fixture)
        cls.server = gateway.Server(("127.0.0.1", 0), gateway.Handler)
        cls.thread = threading.Thread(target=cls.server.serve_forever)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        cls.thread.join()
        gateway.SHUTDOWN.set()
        cls.tmp.cleanup()

    def req(self, method, path, body=None, auth=True, host="127.0.0.1:8765", extra=None):
        headers = {"Host":host}
        if auth:
            headers["Authorization"] = "Bearer " + gateway.TOKEN
        if body is not None:
            headers["Content-Type"] = "application/json"
            body = json.dumps(body)
        headers.update(extra or {})
        conn = http.client.HTTPConnection("127.0.0.1", self.server.server_port, timeout=5)
        try:
            conn.request(method, path, body, headers)
            response = conn.getresponse()
            raw = response.read()
            return response.status, json.loads(raw) if response.getheader("Content-Type") == "application/json" else raw
        finally:
            conn.close()

    def test_auth_and_input(self):
        self.assertEqual(self.req("GET", "/v1/health", auth=False)[0], 401)
        self.assertEqual(self.req("GET", "/v1/health", host="evil.example")[0], 403)
        self.assertEqual(self.req("GET", "/v1/health", extra={"Origin":"http://evil.example"})[0], 403)
        self.assertEqual(self.req("GET", "/", auth=False)[0], 200)
        code, data = self.req("GET", "/v1/models")
        self.assertEqual(code, 200)
        self.assertEqual([x["name"] for x in data], ["model.gguf"])
        self.assertEqual(self.req("POST", "/v1/inferences", {"model_id":"../model.gguf", "prompt":"foo"})[0], 422)
        self.assertEqual(self.req("POST", "/v1/inferences", {"prompt":"x"*20000})[0], 413)
        self.assertEqual(self.req("POST", "/v1/reserve", {"percent":24})[0], 422)
        self.assertEqual(self.req("POST", "/v1/reserve", {"percent":25}, auth=False, extra={"Cookie":"nativeai="+gateway.TOKEN})[0], 403)

    def test_singleflight_cancel_and_completion(self):
        model = self.req("GET", "/v1/models")[1][0]["id"]
        request = {"model_id":model, "prompt":"hello"}
        code, job = self.req("POST", "/v1/inferences", request)
        self.assertEqual(code, 202)
        path = "/v1/jobs/" + job["job_id"]
        self.assertEqual(self.req("POST", "/v1/inferences", request)[0], 409)
        self.assertEqual(self.req("POST", "/v1/reserve", {"percent":30})[0], 409)
        self.assertEqual(self.req("DELETE", path)[0], 202)
        self.wait(path, "cancelled")
        code, job = self.req("POST", "/v1/inferences", request)
        self.assertEqual(code, 202)
        result = self.wait("/v1/jobs/" + job["job_id"], "completed")
        self.assertEqual(result["text"], "helloworld")

    def wait(self, path, state):
        for _ in range(80):
            result = self.req("GET", path)[1]
            if result["state"] != "running":
                self.assertEqual(result["state"], state)
                return result
            time.sleep(.05)
        self.fail("job did not terminate")


if __name__ == "__main__":
    unittest.main()
