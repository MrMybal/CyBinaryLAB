---
id: troubleshooting
title: Solve a problem
description: Check the scope, inputs and available tools, then confirm that the task succeeds.
section: Help
order: 50
previous: library
next:
revision: 3
---

Choose the symptom below. If you are unsure which tool to use, return to [the task overview](doc:overview#choose-an-analysis). Keep the exact error message when a check does not resolve the problem.

## An analysis or digest is missing {#analysis}

**Check:** look at the status bar for a running job or queued work, and check **Scope**. Initial digests are automatic only for files up to 512 MiB. An empty findings list is different from an analysis that has not run.

**Action:** wait for the queue or run **F5** for the required whole-file digests and analyses. If you stopped the queue with **Esc**, start the required analysis again. For a local examination, select the intended bytes and choose **Selection** in the analysis scope; use the whole file for a complete scan.

**Expected result:** the status bar becomes idle and the relevant page shows completed results or an empty result. The digests queued by **Run full analysis** cover the whole file even when other analyses use a selection. See [analysis scope](doc:analysis#summary).

## An offset opens the wrong location {#offsets}

**Check:** the hex widget's field uses hexadecimal; **Ctrl+G** also accepts decimal with a `#` prefix. For example, hexadecimal `100` and decimal `#256` identify the same byte.

**Action:** use **Ctrl+G**, enter the intended base and check the offset in the inspector. After comparing files or reconstructing fragments, distinguish offsets in each source from logical reconstructed offsets.

**Expected result:** the selected bytes and the inspector agree with the range you intended to examine. See [byte inspection](doc:analysis#hex).

## A tool is unavailable or a signature is unverified {#backends}

| Symptom | Check and remedy | Expected result |
|---|---|---|
| Executable inspection or disassembly is unavailable | Use a build with LIEF for PE/ELF/Mach-O inspection and LIEF plus Capstone for disassembly. Choose a code section in an inspected executable. | The executable sections appear and **Disassemble** can decode a supported section. |
| PDF attachments or JPEG coefficients are unavailable | These need the optional qpdf or JPEG backend respectively. Use a build with the required backend. | The corresponding action is available for supported input. |
| An artifact says **Signature only** | Native structural validation covers PNG, BMP, WAV and ZIP/ZIP64. Other signatures, truncated data or damaged structures need further examination. | You can distinguish a candidate signature from a validated complete artifact. |
| A YARA rule fails with a line number | Read the reported line; regular expressions, modules and `for` loops are outside the native subset. Adapt the rule to [the supported syntax](doc:analysis#rules). | The rule runs or reports a specific remaining syntax error. |
| A disk image has no file list | Read its partitions, then open a FAT12/16/32 volume. For a single FAT volume image, choose **Read a FAT file system**. NTFS, exFAT and ext4 are not supported. | A supported FAT volume lists files; deleted entries still require content verification. |

For custom builds, see [optional backends](doc:library#optional). High entropy and executable indicators are leads to investigate, rather than conclusions about encryption or malicious behavior.

## Comparison is empty or unavailable {#comparison}

**Check:** verify the two filenames in **Compare** and whether the analysis has run. Opening the second file alone does not produce a comparison result.

**Action:** choose the intended second file, set **Scope**, then choose **Compare files**. Changing or closing the second source invalidates its previous comparison. After an insertion or deletion, read the offset of each side separately.

**Expected result:** changed ranges appear, or the page explicitly states that the compared ranges are identical. Follow [the comparison steps](doc:analysis#compare).

## A report or case is incomplete {#report}

**Check:** confirm the evidence filename, the completed analyses and the case's bookmark list. A report includes the results already available; it does not start missing analyses.

**Action:** complete the required analyses, save bookmark edits with **Save the bookmark**, then export a new report to a writable folder. Reopen the same evidence to retrieve its case from the application preferences, not from the evidence folder.

**Expected result:** the saved HTML shows the expected evidence identity, digests, findings and notes. Read [case details and report export](doc:case).

## The chat cannot connect or find a conversation {#chat}

**Check:** verify the provider, endpoint, model and API key. A local Ollama service must be running, and the selected model must support tool calls. Connection settings must be supplied again after restarting the application.

**Action:** open the evidence first, correct the connection settings and choose **Connect** or **Resume conversation**. Wait for history lookup. To resume an earlier exchange, reopen the same normalized paths and unchanged contents for the primary and comparison files.

**Expected result:** the conversation opens and tool activity refers to the intended `e1` and, if present, `e2`. A changed file or comparison has a separate history. See [chat connection and history](doc:chat).

## An external MCP client cannot start the server {#mcp}

**Check:** confirm that the copied configuration points to the installed `cybinarylab-mcp` executable and that every `--file` path exists. Keep the communication library shipped beside the executable.

**Action:** copy **MCP → Copy client configuration** again after opening the intended evidence, update the client configuration and restart its stdio server. Use `cybinarylab-mcp --version` to check that the executable loads; keep its exact error if it does not.

**Expected result:** `operations.list_evidence` reports the authorized sources. If an operation returns a `jobId`, collect its result through `jobs.get_job` rather than treating the initial response as the final output. See [the MCP workflow](doc:mcp#jobs).

## The manual is blank or reading notes disappear {#reader}

**Blank reader:** extract or copy the complete `Documentation/` folder. Open `Documentation.html` with `DocData/` beside it. Copying the HTML alone is insufficient. Reopen it in a current browser; no web server is required.

**Missing topic:** return to the overview and use the tree or search. Clear search filters if necessary. Report the exact help link if a button still opens a missing topic.

**Missing reading notes:** open the same manual in the same browser and choose **My space**. Browser storage rules can prevent persistence; when storage is unavailable, export bookmarks and notes before closing the temporary session. The JSON export preserves a copy; this reader version has no import command. These notes are separate from the application's case files.

**Expected result:** the reader displays the navigation and page text; available notes appear in **My space** and can be exported. If a diagram or graph is unreadable at the current size, enlarge it within the reader or use its text explanation. **Escape** closes enlargement.

## Keep useful details for support {#support}

Record the application version, operating system, action, scope and exact error message. For a manual problem, also record the page address and browser version. For a backend problem, indicate which optional backends the build includes. Review filenames, screenshots and analysis excerpts before sharing evidence-related information through your usual support channel.


## An update cannot be installed {#updates}

**Private release / HTTP 404:** sign in to GitHub and download the offline installer or complete portable ZIP manually. The embedded updater cannot authenticate to private assets.

**Trust downgrade / Ed25519:** ordinary updates intentionally reject changing to GitHub trust. Follow the [data-preserving migration](doc:overview#updates).

**Hash mismatch:** discard the altered or incomplete download and obtain a fresh copy from the same release. Never disable verification.

**Portable path outside the copy:** use a writable folder whose `UserData` and `_cyinstall` paths do not link outside that copy. Back up data before transferring it into a fresh extraction.

**DEB update requires elevation:** allow APT to install the verified local package with administrator rights. Preserve the installed package format; no publisher APT repository is needed.
