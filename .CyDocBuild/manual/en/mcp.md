---
id: mcp
title: Connect an MCP client
description: Configure stdio and retrieve results from CyToolsCore jobs.
section: Integration
order: 30
previous: chat
next: library
revision: 4
---

## Configure stdio {#configuration}

Open the evidence and choose **MCP → Copy client configuration**. Add the `cybinarylab` entry to your client's MCP settings. The client starts `cybinarylab-mcp` with one `--file` argument per permitted file. Restart the server after updating the file arguments.

The server reports the authorized evidence as opaque IDs. File imports, exports and task sharing are unavailable in this host. Run `cybinarylab-mcp --version` to see the loaded CyToolsCore and CyMCPSDK versions.

Use the configuration copied by your installation so that the executable and file paths are correct. A stdio client starts the server itself; it does not connect to an HTTP address. If the server fails to start, [check its path and file arguments](doc:troubleshooting#mcp).

## Submit and collect a job {#jobs}

The distributed server enables embedded Code Mode and initially exposes six tools. `--no-code-mode` retains the five discovery and resource tools. Search with
`cy_tools_search({view:"categories"})` to see category counts, then
`cy_tools_search({category:"operations",query:"bytes"})` to find an operation.
Load its input schema with `cy_tools_describe({name:"operations.read_bytes"})`.

1. Use `cy_tools_call` with `name:"operations.list_evidence"` and `arguments:{"parameters":{}}` to identify the evidence IDs.
2. Call `operations.read_bytes` through the same gateway with `arguments:{"parameters":{"evidence":"e1","offset":0,"length":2}}`.
3. Read `jobId` from `structuredContent.result` and call `jobs.get_job` through `cy_tools_call` with `arguments:{"jobId":"RETURNED_ID"}`. Use `outputs` when the job is `Completed`, or inspect `error` if it fails.
4. Call `tasks.finish_task` through the gateway when you have collected the results. A disconnected client releases its temporary tasks.

`tool.can_run` checks parameters and backend selection; `jobs.cancel_job` requests cancellation.
Evidence operations use the native backend and `Normal` priority. The server advertises executable tools when their optional backends are available.
With `--direct-tools`, the previous `op_*` and `cy_*` names remain available directly.

## Filter and chain results {#gateway}

Add `grep:{text:"offset",limit:10,context_lines:1}` to `cy_tools_call` when reading
a completed job. Only matching lines and their context reach the agent. Continue
with `cy_resources_grep`, keeping the returned `resource.uri`, `nextCursor` and all
grep options. The result is retained privately; the analysis is not repeated.

Code Mode is enabled by default: `cy_tools_execute` can chain the
discovered APIs in embedded JavaScript and return only the useful final value.
The application executes it without Node.js or a shell. The five individual
discovery/call/resource tools remain usable when Code Mode is disabled.

The bundled documentation index exposes links with
`cy_tools_search({view:"documentation"})`. Only entries marked `readable:true`
can be read through `cy_resources_read`. The index does not download links or read document contents during startup. The guide and CyDoc text are registered as explicit resources. Use `--config` to customize the index.
External CLI agents use their native MCP stdio configuration.

```diagram
{"type":"sequence","title":"Collect an asynchronous analysis result","description":"The operation returns a job identifier. The client queries that job until it completes or fails, reads its output, then releases the task.","actors":[{"id":"client","label":"MCP client"},{"id":"server","label":"CyBinaryLab server"}],"messages":[{"from":"client","to":"server","label":"operations.read_bytes"},{"from":"server","to":"client","label":"jobId","reply":true},{"from":"client","to":"server","label":"jobs.get_job(jobId), repeat if pending"},{"from":"server","to":"client","label":"Completed + outputs, or error","reply":true},{"from":"client","to":"server","label":"tasks.finish_task"}]}
```
