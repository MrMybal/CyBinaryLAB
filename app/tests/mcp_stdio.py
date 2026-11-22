import hashlib
import json
import pathlib
import subprocess
import sys
import tempfile
import time


def exchange(server, request):
    server.stdin.write(json.dumps(request) + "\n")
    server.stdin.flush()
    line = server.stdout.readline()
    if not line:
        raise AssertionError(f"MCP server closed stdout, exit code {server.poll()}")
    reply = json.loads(line)
    assert reply["id"] == request["id"], reply
    assert "result" in reply, reply
    return reply["result"]


def test(executable, fixture):
    native = json.loads(subprocess.check_output([executable, "--version"], encoding="utf-8"))
    assert native["version"] == "0.14.1" and native["abi"] == 1, native
    original = fixture.read_bytes()
    with tempfile.TemporaryDirectory() as directory:
        peer = pathlib.Path(directory) / "épreuve comparable.bin"
        peer.write_bytes(b"\x00" + original[1:])
        with subprocess.Popen(
            [executable, "--file", str(fixture), "--file", str(peer)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, encoding="utf-8",
        ) as server:
            serial = 0

            def send(method, params):
                nonlocal serial
                serial += 1
                request = {"jsonrpc": "2.0", "id": serial, "method": method, "params": params}
                return exchange(server, request)

            def tool(name, arguments, *, fails=False):
                result = send("tools/call", {"name": name, "arguments": arguments})
                assert result.get("isError", False) == fails, result
                if not fails:
                    return result["structuredContent"]["result"]

            def wait(job):
                for _ in range(100):
                    if job["state"] in {"Completed", "Failed", "Cancelled"}:
                        return job
                    time.sleep(0.01)
                    job = tool("cy_get_job", {"jobId": job["jobId"]})
                raise AssertionError(f"Evidence job did not finish: {job}")

            def call(name, arguments, *, fails=False, invalid_parameters=False):
                task = tool("cy_begin_task", {})
                session = {"sessionId": task["sessionId"]}
                job = None
                try:
                    job = tool(f"op_{name}", {"parameters": arguments, **session}, fails=invalid_parameters)
                    if invalid_parameters:
                        return None
                    assert job["state"] == "Queued", job
                    job = wait(job)
                    assert job["state"] == ("Failed" if fails else "Completed"), job
                    return job["outputs"]
                finally:
                    closed = tool("cy_finish_task", {**session, "cancelRunning": True})
                    assert closed["closed"], closed
                    if job:
                        tool("cy_get_job", {"jobId": job["jobId"]}, fails=True)

            init = send("initialize", {"protocolVersion": "2025-11-25", "capabilities": {}, "clientInfo": {"name": "stdio-test", "version": "1"}})
            assert init["serverInfo"]["name"] == "CyBinaryLab", init
            server.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}) + "\n")
            server.stdin.flush()

            catalog = []
            cursor = {}
            while True:
                page = send("tools/list", cursor)
                catalog.extend(page["tools"])
                if "nextCursor" not in page:
                    break
                cursor = {"cursor": page["nextCursor"]}
            names = {tool["name"] for tool in catalog}
            assert {"op_list_evidence", "op_read_bytes", "cy_get_job", "cy_finish_task"} <= names, names
            status = call("ai_communication_status", {"includeOperations": True})
            assert status["native"] == native, status
            assert all(operation["annotations"]["readOnlyHint"] for operation in status["operations"]), status
            inventory = call("list_evidence", {})
            assert inventory["evidence"] == [
                {"id": "e1", "name": fixture.name, "size": len(original)},
                {"id": "e2", "name": peer.name, "size": len(original)},
            ]
            header = {"evidence": "e1", "offset": 0, "length": 2}
            preflight = {"operationId": "read_bytes", "parameters": header}
            assert tool("cy_can_run", preflight)["canRun"]
            assert tool("cy_estimate", preflight) == {"cpuThreads": 1, "networkRequired": False}
            assert not tool("cy_can_run", {**preflight, "backendId": "unknown"})["canRun"]
            assert call("read_bytes", header)["hex"] == "4d5a"
            assert call("sha256_range", header)["sha256"] == hashlib.sha256(b"MZ").hexdigest()
            assert call("search_hex", {"evidence": "e1", "pattern": "4D 5?"})["hits"][0] == {"offset": 0, "length": 2}
            assert call("scan_signatures", {"evidence": "e1"})["range"]["length"] == len(original)
            assert call("triage", {"evidence": "e1"})["entropy"]
            difference = call("compare", {"left": "e1", "right": "e2", "left_length": 2, "right_length": 2})
            assert difference["hunks"] == [{"kind": "replacement", "left": {"offset": 0, "length": 1}, "right": {"offset": 0, "length": 1}}]
            call("read_bytes", {**header, "evidence": "e3"}, fails=True)
            call("read_bytes", {**header, "path": str(peer)}, invalid_parameters=True)
            call("read_bytes", {**header, "offset": len(original)}, fails=True)
            tool("cy_import_file", {"source": str(peer)}, fails=True)
            tool("cy_submit_job", {"operationId": "unknown", "parameters": {}}, fails=True)
            expired = wait(tool("op_read_bytes", {"parameters": header, "queueTimeout": 1e-12}))
            assert expired["state"] == "Failed" and expired["error"]["code"] == "Timeout", expired
            job = wait(tool("op_read_bytes", {"parameters": header}))
            assert job["outputs"]["hex"] == "4d5a", job
            tool("cy_export_job", {"jobId": job["jobId"], "destination": directory}, fails=True)
            tool("cy_share_job", {"jobId": job["jobId"], "visibility": "Global"}, fails=True)
            tool("cy_finish_task", {})
            if inventory["lief"]:
                info = call("inspect_executable", {"evidence": "e1"})
                assert info["format"] == "PE", info
                text = next(section for section in info["images"][0]["sections"] if section["name"] == ".text")
                if inventory["capstone"]:
                    page = call("disassemble_section", {"evidence": "e1", "image": 0, "section": text["index"]})
                    assert page["instructions"], page
                    first = page["instructions"][0]
                    assert first["range"]["offset"] == text["file_range"]["offset"]
                    assert first["virtual_address"] == text["virtual_address"]
            else:
                assert "op_inspect_executable" not in names and "op_disassemble_section" not in names

            # EOF also cleans an implicit task still owned by this MCP connection.
            tool("op_scan_signatures", {"parameters": {"evidence": "e1"}})
            server.stdin.close()
            assert server.wait(timeout=10) == 0, "MCP server failed to exit on EOF"


if __name__ == "__main__":
    test(sys.argv[1], pathlib.Path(sys.argv[2]).resolve())
