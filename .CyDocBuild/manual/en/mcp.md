---
id: mcp
title: Connect an MCP client
description: Configure stdio and retrieve results from CyToolsCore jobs.
section: Integration
order: 30
previous: chat
next: library
revision: 2
---

## Configure stdio {#configuration}

Open the evidence and choose **MCP → Copy client configuration**. Add the `cybinarylab` entry to your client's MCP settings. The client starts `cybinarylab-mcp` with one `--file` argument per permitted file. Restart the server after updating the file arguments.

The server reports the authorized evidence as opaque IDs. File imports, exports and task sharing are unavailable in this host. Run `cybinarylab-mcp --version` to see the loaded CyToolsCore and CyMCPSDK versions.

Use the configuration copied by your installation so that the executable and file paths are correct. A stdio client starts the server itself; it does not connect to an HTTP address. If the server fails to start, [check its path and file arguments](doc:troubleshooting#mcp).

## Submit and collect a job {#jobs}

1. Call `op_list_evidence` with `{"parameters":{}}` to identify the evidence IDs.
2. Call an operation such as `op_read_bytes` with `{"parameters":{"evidence":"e1","offset":0,"length":2}}`.
3. Read `jobId` from `structuredContent.result` and call `cy_get_job` with it. Use `outputs` when the job is `Completed`, or inspect `error` if it fails.
4. Call `cy_finish_task` when you have collected the results. A disconnected client releases its temporary tasks.

`cy_can_run` checks parameters and backend selection. `cy_cancel_job` requests cancellation. Evidence operations use the native backend and `Normal` priority. The server advertises executable tools when the corresponding optional backends are available.

```diagram
{"type":"sequence","title":"Collect an asynchronous analysis result","description":"The operation returns a job identifier. The client queries that job until it completes or fails, reads its output, then releases the task.","actors":[{"id":"client","label":"MCP client"},{"id":"server","label":"CyBinaryLab server"}],"messages":[{"from":"client","to":"server","label":"op_read_bytes(parameters)"},{"from":"server","to":"client","label":"jobId","reply":true},{"from":"client","to":"server","label":"cy_get_job(jobId), repeat if pending"},{"from":"server","to":"client","label":"Completed + outputs, or error","reply":true},{"from":"client","to":"server","label":"cy_finish_task"}]}
```
