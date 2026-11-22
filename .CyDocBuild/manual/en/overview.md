---
id: overview
title: Getting started with CyBinaryLab
description: Open an evidence file and choose a workspace.
section: Guide
order: 0
revision: 1
---

## Open a file {#open-a-file}

Start CyBinaryLab and choose **File → Open file**, press **Ctrl+O**, or drop a file on the window. The application opens evidence for reading. Use the file workspace to view the bytes, select a range, and launch an analysis. Open **Help → User manual** or press **F1** to return to this guide.

Choose **File → Compare with file** to open a second source. The standalone executable also accepts the primary file and an optional comparison file as its two command-line arguments. Use **View** to choose the workspace language and theme.

## Choose an analysis {#choose-an-analysis}

- [Inspect bytes, compare files and recover artifacts](doc:analysis#hex).
- [Ask questions about open evidence and resume a conversation](doc:chat#connect).
- [Connect an external MCP client](doc:mcp#configuration).
- [Integrate the C++20 engine or the CyUI panels](doc:library#build).

## Try a sample {#try-a-sample}

The source checkout includes `tests/corpus`. Start with `formats/extension_changee.txt` and look at the first bytes to identify its real format. The `documents` and `messages` folders contain short French samples for comparison and historical cipher exercises. Check the source folder `corriges` after completing an exercise.
