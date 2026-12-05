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
    assert native["version"].startswith("0.15.") and native["abi"] == 1 and native["cymcp"] == "0.8.0", native
    original = fixture.read_bytes()
    with tempfile.TemporaryDirectory() as directory:
        peer = pathlib.Path(directory) / "épreuve comparable.bin"
        peer.write_bytes(b"\x00" + original[1:])
        with subprocess.Popen(
            [executable, "--direct-tools", "--file", str(fixture), "--file", str(peer)],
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


def test_gateway(executable, fixture, code_mode=False, trace_checker=None):
    import os
    with tempfile.TemporaryDirectory(prefix="cybinarylab-mcp-") as directory:
        root = pathlib.Path(directory) / "réglages"
        root.mkdir()
        guide = root / "guide.md"
        guide.write_text("CYBINARYLAB_PRIVATE_PAYLOAD\nsecond line\n", encoding="utf-8")
        config = root / "gateway.json"
        config.write_text(json.dumps({
            "codeMode": code_mode,
            "documentation": [
                {"id": "ai", "title": "Agent guide", "uri": "app://docs/ai", "kind": "ai", "format": "markdown"},
                {"id": "manual", "title": "CyDoc manual", "uri": "https://example.test/manual", "format": "cydoc"},
            ],
            "resources": {"app://docs/ai": "guide.md"},
        }), encoding="utf-8")
        trace = pathlib.Path(directory) / "shared.cytrace"
        environment = dict(os.environ, CYBINARYLAB_TRACE_FILE=str(trace))
        command = [executable, "--file", str(fixture)]
        if code_mode:
            environment["CYBINARYLAB_GATEWAY_CONFIG"] = str(config)
        else:
            command += ["--config", str(config)]
        with subprocess.Popen(command,
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, encoding="utf-8", env=environment) as server:
            serial = 0

            def send(method, params):
                nonlocal serial
                serial += 1
                return exchange(server, {"jsonrpc": "2.0", "id": serial, "method": method, "params": params})

            def raw(name, arguments):
                result = send("tools/call", {"name": name, "arguments": arguments})
                assert not result.get("isError"), result
                return result["structuredContent"]

            def call(name, arguments):
                return raw("cy_tools_call", {"name": name, "arguments": arguments})["result"]

            send("initialize", {"protocolVersion": "2025-11-25", "capabilities": {}, "clientInfo": {"name": "gateway-test", "version": "1"}})
            names = {entry["name"] for entry in send("tools/list", {})["tools"]}
            assert len(names) == (6 if code_mode else 5), names
            assert ("cy_tools_execute" in names) == code_mode
            categories = raw("cy_tools_search", {"view": "categories"})
            assert sum(entry["functions"] for entry in categories["categories"]) == categories["total_functions"], categories
            assert {"operations", "jobs", "tasks"} <= {entry["name"] for entry in categories["categories"]}
            found = raw("cy_tools_search", {"category": "operations", "query": "bytes"})["tools"]
            assert any(entry["name"] == "operations.read_bytes" for entry in found), found
            assert all("inputSchema" not in entry for entry in found)
            assert "inputSchema" in raw("cy_tools_describe", {"name": "operations.read_bytes"})
            docs = raw("cy_tools_search", {"view": "documentation"})["documentation"]
            assert {doc["id"]: doc["readable"] for doc in docs} == {"ai": True, "manual": False}
            assert "CYBINARYLAB_PRIVATE_PAYLOAD" in json.dumps(raw("cy_resources_read", {"uri": "app://docs/ai"}))
            task = call("tasks.begin_task", {})
            args = {"parameters": {"evidence": "e1", "offset": 0, "length": 2}, "sessionId": task["sessionId"]}
            job = call("operations.read_bytes", args)
            while job["state"] in {"Queued", "Running", "Cancelling"}:
                time.sleep(0.01)
                job = call("jobs.get_job", {"jobId": job["jobId"]})
            assert job["outputs"]["hex"] == "4d5a", job
            grep = {"text": "e", "ignore_case": True, "limit": 1, "context_lines": 1}
            page = raw("cy_tools_call", {"name": "jobs.get_job", "arguments": {"jobId": job["jobId"]}, "grep": grep})
            uri = page["resource"]["uri"]
            assert page["matches"] and "before" in page["matches"][0]
            # Deleting the job before reading subsequent pages proves no command is replayed.
            call("tasks.finish_task", {"sessionId": task["sessionId"]})
            pages = 1
            while "nextCursor" in page:
                page = raw("cy_resources_grep", {**grep, "uri": uri, "cursor": page["nextCursor"]})
                pages += 1
                assert pages < 100
            assert pages > 1
            if code_mode:
                script = """
                  async function completed(name, parameters) {
                    let job = (await tools.call(name, {parameters})).result;
                    while (['Queued','Running','Cancelling'].includes(job.state))
                      job = (await tools.call('jobs.get_job',{jobId:job.jobId})).result;
                    if (job.state !== 'Completed') throw new Error('Analysis failed');
                    return job.outputs;
                  }
                  try {
                    const inventory = await completed('operations.list_evidence',{});
                    const bytes = await completed('operations.read_bytes',{evidence:inventory.evidence[0].id,offset:0,length:2});
                    return {hex:bytes.hex, marker:input.marker};
                  } finally { await tools.call('tasks.finish_task',{cancelRunning:true}); }
                """
                chain = raw("cy_tools_execute", {"code": script, "input": {"marker": "CYBINARYLAB_PRIVATE_PAYLOAD"}})
                assert chain["result"]["hex"] == "4d5a" and chain["calls"] >= 3, chain
            server.stdin.close()
            assert server.wait(timeout=10) == 0
        if trace.exists() and trace_checker:
            subprocess.run([trace_checker, "--check-trace", str(trace)], check=True, timeout=10)


def test_defaults(executable, code_mode):
    import os
    environment = dict(os.environ)
    environment.pop("CYBINARYLAB_GATEWAY_CONFIG", None)
    with subprocess.Popen([executable], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          encoding="utf-8", env=environment) as server:
        serial = 0
        def send(method, params):
            nonlocal serial
            serial += 1
            return exchange(server, {"jsonrpc":"2.0", "id":serial, "method":method, "params":params})
        def raw(name, arguments):
            result = send("tools/call", {"name":name, "arguments":arguments})
            assert not result.get("isError"), result
            return result["structuredContent"]
        send("initialize", {"protocolVersion":"2025-11-25", "capabilities":{}, "clientInfo":{"name":"defaults", "version":"1"}})
        bootstrap = send("tools/list", {})
        assert len(bootstrap["tools"]) == (6 if code_mode else 5), bootstrap
        assert "cybinarylab://documentation" not in json.dumps(bootstrap)
        docs = raw("cy_tools_search", {"view":"documentation"})["documentation"]
        assert len(docs) == 3 and sum(doc["readable"] for doc in docs) == 2, docs
        reader = next(doc for doc in docs if doc["id"] == "manual")
        assert reader["uri"].startswith("file:") and reader["format"] == "cydoc", reader
        guide = raw("cy_resources_read", {"uri":"cybinarylab://documentation/ai"})
        assert "CyBinaryLab agent integration" in json.dumps(guide), guide
        if code_mode:
            count = raw("cy_tools_search", {"view":"categories"})["total_functions"]
            assert raw("cy_tools_execute", {"code":"return tools.search({view:'categories'}).total_functions;"})["result"] == count
        server.stdin.close()
        assert server.wait(timeout=10) == 0


if __name__ == "__main__":
    if len(sys.argv) > 3 and sys.argv[3].startswith("defaults-"):
        test_defaults(sys.argv[1], sys.argv[3] == "defaults-on")
    elif len(sys.argv) > 3:
        test_gateway(sys.argv[1], pathlib.Path(sys.argv[2]).resolve(), sys.argv[3] == "code",
                     sys.argv[4] if len(sys.argv) > 4 else None)
    else:
        test(sys.argv[1], pathlib.Path(sys.argv[2]).resolve())
