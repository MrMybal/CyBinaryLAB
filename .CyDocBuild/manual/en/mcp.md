---
id: mcp
title: Connect an MCP client
description: Configure stdio and retrieve results from CyToolsCore jobs.
section: Guide
parent: chat
order: 30
revision: 1
---

## Configure stdio {#configuration}

Open the evidence and choose **MCP → Copy client configuration**. Add the `cybinarylab` entry to your client's MCP settings. The client starts `cybinarylab-mcp` with one `--file` argument per permitted file. Restart the server after updating the file arguments.

The server reports the authorized evidence as opaque IDs. File imports, exports and task sharing are unavailable in this host. Run `cybinarylab-mcp --version` to see the loaded CyToolsCore and CyMCPSDK versions.

## Submit and collect a job {#jobs}

1. Call `op_list_evidence` with `{"parameters":{}}` to identify the evidence IDs.
2. Call an operation such as `op_read_bytes` with `{"parameters":{"evidence":"e1","offset":0,"length":2}}`.
3. Read `jobId` from `structuredContent.result` and call `cy_get_job` with it. Use `outputs` when the job is `Completed`, or inspect `error` if it fails.
4. Call `cy_finish_task` when you have collected the results. A disconnected client releases its temporary tasks.

`cy_can_run` checks parameters and backend selection. `cy_cancel_job` requests cancellation. Evidence operations use the native backend and `Normal` priority. The server advertises executable tools when the corresponding optional backends are available.
