---
id: overview
title: Getting started with CyBinaryLab
description: Open an evidence file and find your way around the workspace.
section: Guide
order: 0
revision: 3
---

## Open a file {#open-a-file}

Start CyBinaryLab and choose **Open file…** on the welcome screen, **File → Open file**, or press **Ctrl+O**. You can also drop a file anywhere on the window, or reopen one from **Recent files**. The application opens evidence for reading only. Open **Help → User manual** or press **F1** to return to this guide.

As soon as a file opens, CyBinaryLab identifies its format from the first bytes and computes its MD5, SHA-1 and SHA-256 for files up to 512 MiB. It also looks for a partition table. Choose **File → Compare with file** (**Ctrl+Shift+O**) to open a second source. The standalone executable also accepts the primary file and an optional comparison file as its two command-line arguments.

## Find your way around {#workspace}

- The **toolbar** opens files, starts a comparison, jumps to an offset (**Ctrl+G**), finds bytes or text (**Ctrl+F**) and runs **Run full analysis** (**F5**).
- The **sidebar** shows the open evidence and lists the pages: **Overview**, **Hex view** and **Case**, then the analyses (**Artifacts**, **Strings**, **Entropy**, **Executable**, **Disassembly**, **Rules**), the advanced tools (**Volumes**, **Compare**, **Bit planes**, **Carving**) and **AI Chat**. A badge shows how many results a page holds. **Ctrl+1** to **Ctrl+0** switch pages.
- The **inspector** on the right decodes the selected bytes. Hide or show it with **View → Inspector**.
- The **status bar** shows the running analysis, the selection, the offset under the pointer and the file size.

Analyses run in the background, one after the other. Press **Esc** or **Cancel** to stop the running analysis and clear the queue. **View** also chooses the language and the theme; CyBinaryLab keeps these choices and the recent files for the next session.

## Choose an analysis {#choose-an-analysis}

- [Run the full analysis and read the findings](doc:analysis#summary).
- [Inspect bytes, compare files and recover artifacts](doc:analysis#hex).
- [Keep a case, bookmark bytes and export a report](doc:case#report).
- [Run YARA rules and browse disk images](doc:analysis#rules).
- [Ask questions about open evidence and resume a conversation](doc:chat#connect).
- [Connect an external MCP client](doc:mcp#configuration).
- [Integrate the C++20 engine or the CyUI panels](doc:library#build).

## Try a sample {#try-a-sample}

The source checkout includes `tests/corpus`. Open `formats/extension_changee.txt` and look at **Overview**: the identification shows its real format and warns that the extension does not match. The `documents` and `messages` folders contain short French samples for comparison and historical cipher exercises. Check the source folder `corriges` after completing an exercise.
