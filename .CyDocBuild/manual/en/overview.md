---
id: overview
title: Discover CyBinaryLab
description: Identify files, inspect their bytes and turn findings into a documented case.
section: Guide
order: 0
previous:
next: quickstart
revision: 8
---

CyBinaryLab is a desktop workspace and a C++20 library for file and binary forensics. Start from a file's bytes, identify its format, inspect embedded content and compare it with another source. The desktop application opens evidence read-only; you choose where to save extracted files and reports.

For a first investigation, follow [your first file analysis](doc:quickstart). For an existing task, use [the analysis guide](doc:analysis) or [troubleshooting](doc:troubleshooting). Developers can go directly to [library and UI integration](doc:library).

## Open a file {#open-a-file}

Start CyBinaryLab and choose **Open file…** on the welcome screen, **File → Open file**, or press **Ctrl+O**. You can also drop a file anywhere on the window, or reopen one from **Recent files**. The application opens evidence for reading only. Open **Help → User manual** or press **F1** to return to this guide.

As soon as a file opens, CyBinaryLab identifies its format from the first bytes and computes its MD5, SHA-1 and SHA-256 for files up to 512 MiB. It also looks for a partition table. Choose **File → Compare with file** (**Ctrl+Shift+O**) to open a second source. The standalone executable also accepts the primary file and an optional comparison file as its two command-line arguments.

## Find your way around {#workspace}

Before exploring the tools, choose how to run the application:

- **Installed copy:** run the Windows `*-setup.exe` or Linux `*-setup.run` you received. On Linux, make the setup executable with `chmod +x`. Application data stays in your profile. On Ubuntu 24.04+, install the DEB with `sudo apt install ./CyBinaryLab-0.5.2-linux-x64.deb`. It lives in `/opt/mrmybal.cybinarylab` and retains per-user data. Choose RUN or DEB and retain that format.
- **Portable copy:** extract the complete `*-portable.zip` into its own writable folder and run `bin/CyBinaryLab.exe` on Windows or `bin/CyBinaryLab` on Linux. Settings go to `UserData/config/settings.ini`; cases and conversations go to `UserData/data/cases` and `UserData/data/chat`. Keep the complete folder together when moving it. Evidence files remain at their original paths.

Windows EXE and Linux RUN installers propose a folder named **CyBinaryLab**: `%LOCALAPPDATA%/Programs/CyBinaryLab` on Windows and `~/.local/opt/CyBinaryLab` on Linux. You can choose another writable destination in setup; Program Files is not required. The DEB package keeps its APT-managed system location; choose RUN if you need a custom Linux folder.

Changing a default does not move an existing installation. Keep its current folder for updates. To relocate an installed copy, close it, back up settings/cases/chat outside the program folder, uninstall **keeping user data**, verify that the new target is available, and reinstall there. Do not rename an installed folder or edit its receipts/registry. If a fresh target is occupied, identify its files and follow the existing program's uninstall procedure before rerunning setup; do not append an installer suffix. Complete portable folders retain their supported move behavior.

**Help → Check for updates…** opens CyInstaller on either platform. A portable copy also includes **CyInstallerUpdate** at its root. Update availability depends on access to the release source. Use an offline setup or a new portable archive when that source is unavailable, and back up `UserData/` before manually replacing a portable copy.

- The **toolbar** opens files, starts a comparison, jumps to an offset (**Ctrl+G**), finds bytes or text (**Ctrl+F**) and runs **Run full analysis** (**F5**).
- The **sidebar** shows the open evidence and lists the pages: **Overview**, **Hex view** and **Case**, then the analyses (**Artifacts**, **Strings**, **Entropy**, **Executable**, **Disassembly**, **Rules**), the advanced tools (**Volumes**, **Compare**, **Bit planes**, **Carving**) and **AI Chat**. A badge shows how many results a page holds. **Ctrl+1** to **Ctrl+0** switch pages.
- The **inspector** on the right decodes the selected bytes. Hide or show it with **View → Inspector**.
- The **status bar** shows the running analysis, the selection, the offset under the pointer and the file size.

Analyses run in the background, one after the other. Press **Esc** or **Cancel** to stop the running analysis and clear the queue. **View** also chooses the language and the theme; CyBinaryLab keeps these choices and the recent files for the next session.

## Choose your task {#choose-an-analysis}

- [Run the full analysis and read the findings](doc:analysis#summary).
- [Inspect exact byte ranges](doc:analysis#hex), [compare two files](doc:analysis#compare) or [recover fragments](doc:analysis#recover).
- [Keep a case, bookmark bytes and export a report](doc:case#report).
- [Run YARA rules](doc:analysis#rules) or [browse disk images](doc:analysis#volumes).
- [Ask questions about open evidence and resume a conversation](doc:chat#connect).
- [Connect an external MCP client](doc:mcp#configuration).
- [Integrate the C++20 engine or the CyUI panels](doc:library#build).

## Install updates and migrate older versions {#updates}

Version 0.5.2 uses explicit **GitHub trust**: HTTPS and SHA-256 hashes, without a cryptographic release signature. Obtain the package and `SHA256SUMS.txt` from the [0.5.2 release](https://github.com/MrMybal/CyBinaryLAB/releases/tag/v0.5.2). Windows: `Get-FileHash <file> -Algorithm SHA256`. Linux: `sha256sum -c SHA256SUMS.txt` beside the downloaded files (missing assets are reported separately).

The distribution repository is public. Download offline installers or portable archives and use **Help → Check for updates…** without GitHub authentication. Automatic checks remain disabled in these unchanged binaries. If a check fails, keep the exact error; a failed check does not establish that your version is current.

**Existing Ed25519 installations, including 0.5.0, reject an ordinary update to GitHub trust.** Do not edit their trust state to bypass that protection. Use this explicit migration:

1. Close CyBinaryLab and back up `%LOCALAPPDATA%/CyLabs/CyBinaryLab` on Windows, or `$XDG_DATA_HOME/CyLabs/CyBinaryLab` on Linux (default `~/.local/share/CyLabs/CyBinaryLab`). These contain settings, cases and conversations; back up evidence separately.
2. For an installed copy, use its uninstaller **without deleting user data**, then run the new offline installer as a fresh installation. Keep the same data paths. The identity remains `mrmybal.cybinarylab`.
3. For a portable copy, back up `UserData/`, extract the new complete `*-portable.zip` into a separate empty folder, then copy only `UserData/` into that copy. Start its `bin/CyBinaryLab`; keep the old copy until you have checked your settings, cases and conversations.
4. Reopen the same evidence paths and confirm that cases and conversations are present.

Subsequent updates within the same trust mode use this copy's local `_cyinstall` engine, preserve user data and can offer rollback when a previous version is available. A DEB installation uses APT to install the verified local DEB; package changes require administrator rights. No publisher APT repository is added. Complete `*-portable.zip` archives are for users; `*-portable-payload.zip` files belong to the updater.

## Try a sample {#try-a-sample}

The source checkout includes `tests/corpus`. Open `formats/extension_changee.txt` and look at **Overview**: it identifies PDF content despite the `.txt` extension. [The first-analysis tutorial](doc:quickstart#investigate) walks through this sample. The `documents` and `messages` folders contain short French samples for comparison and historical cipher exercises. Check the source folder `corriges` after completing an exercise. These samples belong to the source checkout and may be absent from an installed application.

## Read and navigate this manual {#manual}

Use the page tree for topics, the page outline for sections and **Previous / Next** for the suggested learning path. Search at the top or press **Ctrl+K**; a result can open the matching section directly. Clear content or code-language filters if a search seems too narrow.

The language selector keeps the same topic in English or French. **My space** in the header stores the manual's bookmarks and private notes in this browser. These reading notes are separate from [evidence bookmarks in a case](doc:case#bookmarks). See [reader troubleshooting](doc:troubleshooting#reader) if the manual or saved notes do not appear.
