import http.server
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import threading


class Model(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def reply(self, value, content_type="application/json"):
        data = (json.dumps(value) + "\n").encode()
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path == "/api/tags":
            self.reply({"models": [{"model": "fixture-model"}]})
        else:
            self.send_error(404)

    def do_POST(self):
        try:
            assert self.path == "/api/chat", self.path
            request = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            assert request["model"] == "fixture-model"
            assert request["stream"] is True
            names = {tool["function"]["name"] for tool in request["tools"]}
            assert {"cy_tools_search", "cy_tools_describe", "cy_tools_call", "cy_resources_read", "cy_resources_grep"} <= names
            assert len(names) in {5, 6}
            assert all("command" not in name and "shell" not in name for name in names)
            tools = [message for message in request["messages"] if message["role"] == "tool"]
            prompts = [message["content"] for message in request["messages"] if message["role"] == "user"]
            self.server.turns += 1
            if prompts[-1] == "Continue the analysis.":
                assert prompts == ["What are the first two bytes of evidence e1?", "Continue the analysis."], prompts
                assert len(tools) == 3 and json.loads(tools[-1]["content"])["hex"] == "4d5a"
                assert any(message.get("content") == "e1 at offset 0 starts with 4d5a." for message in request["messages"])
                message = {"role": "assistant", "content": "Continuing from the evidence read at offset 0."}
            elif not tools:
                assert prompts == ["What are the first two bytes of evidence e1?"], prompts
                message = {"role": "assistant", "content": "", "tool_calls": [{"function": {
                    "name": "cy_tools_search", "arguments": {"category": "evidence", "query": "bytes"},
                }}]}
            elif len(tools) == 1:
                assert json.loads(tools[-1]["content"])["tools"][0]["name"] == "evidence.read_bytes"
                message = {"role": "assistant", "content": "", "tool_calls": [{"function": {
                    "name": "cy_tools_describe", "arguments": {"name": "evidence.read_bytes"},
                }}]}
            elif len(tools) == 2:
                assert "inputSchema" in json.loads(tools[-1]["content"])
                message = {"role": "assistant", "content": "", "tool_calls": [{"function": {
                    "name": "cy_tools_call", "arguments": {"name": "evidence.read_bytes", "arguments": {"evidence": "e1", "offset": 0, "length": 2}},
                }}]}
            else:
                assert len(tools) == 3
                result = json.loads(tools[-1]["content"])
                assert result == {"range": {"offset": 0, "length": 2}, "hex": "4d5a"}, result
                message = {"role": "assistant", "content": "e1 at offset 0 starts with 4d5a."}
            self.reply({"message": message, "done": True, "done_reason": "stop"}, "application/x-ndjson")
        except (AssertionError, KeyError, ValueError) as error:
            self.server.failure = repr(error)
            self.send_error(400, "Invalid chat request")


def test(probe, fixture):
    with tempfile.TemporaryDirectory() as scratch, http.server.ThreadingHTTPServer(("127.0.0.1", 0), Model) as server:
        server.failure = None
        server.turns = 0
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            url = f"http://127.0.0.1:{server.server_port}"
            root = pathlib.Path(scratch)
            storage = root / "history"
            primary = root / "evidence.bin"
            peer = root / "copy" / primary.name
            original = pathlib.Path(fixture).read_bytes()
            primary.write_bytes(original)
            peer.parent.mkdir()
            peer.write_bytes(original)

            def run(evidence, mode, *extra):
                result = subprocess.run([probe, url, str(evidence), str(storage), mode, *map(str, extra)],
                                        capture_output=True, text=True, timeout=40)
                assert not server.failure, server.failure
                assert result.returncode == 0, result.stderr

            run(primary, "first")
            run(primary, "resume")
            run(primary, "new")
            run(peer, "separate")
            run(primary, "separate", peer)
            previous = primary.stat()
            primary.write_bytes(bytes([original[0] ^ 0xff]) + original[1:])
            os.utime(primary, ns=(previous.st_atime_ns, previous.st_mtime_ns))
            run(primary, "separate")
            assert server.turns == 9, server.turns
            files = list(storage.rglob("*.json"))
            assert len(files) == 2, files
            histories = [file.read_text(encoding="utf-8") for file in files]
            assert sum("Continuing from the evidence read" in history for history in histories) == 1
            assert all("fixture-auth-only" not in history for history in histories)
        finally:
            server.shutdown()
            worker.join()


if __name__ == "__main__":
    test(sys.argv[1], sys.argv[2])
