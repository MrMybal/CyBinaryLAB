# CyBinaryLab 0.5.2

[Français](VERSION.fr.md)

Changes in 0.5.2:

- Updated CyInstaller engine, explicit GitHub trust (HTTPS and SHA-256, no cryptographic release signature).
- Windows EXE, Linux RUN and DEB installers, and complete portable ZIPs for both platforms.
- Manual migration for existing Ed25519 installations; the public distribution supports downloads and manual checks without authentication.
- Portable path boundary checks, stable application/data identity and refreshed bilingual offline help.

- CyUI 1.3.0 HexView integration, with selection actions and consistent comparison controls.
- CyDoc 0.2.0 offline reader, a guided first investigation, troubleshooting and complete English/French learning paths with stable links.
- Windows and Linux x64 release preparation with offline installers and portable distributions.

Capabilities retained in this release:

- C++20 library for signature matching, carving, fragment recovery, hex inspection, PRONOM and optional executable disassembly.
- Reusable CyUI panels, plus a separate standalone workspace with per-evidence chat history and a CyToolsCore 0.14.1 MCP companion.
- English and French offline manuals with an in-app help entry.
- MD5/SHA-1/SHA-256 digests, MBR/GPT partition tables, FAT volumes with deleted files, YARA rules (native subset), executable indicators and fuzzing targets.
- Redesigned workspace: continuous hex view, inspector, guided pages, and a case file with bookmarks, timeline and HTML report.

Recompile clients built against 0.4 with the 0.5 headers. The executable analysis structures expose section executability and instruction byte order. External MCP clients submit `op_*` jobs and read results with `cy_get_job`.

Version 0.5.2 was built and tested on Windows x64 and Ubuntu 24.04 x64 under WSL2. Both builds include LIEF 1.0.0 and Capstone 5.0.7; qpdf and JPEG coefficient backends remain optional and are not enabled in these packages. Linux requires glibc 2.39 or later, libcurl and an X11 or Wayland desktop. The [standalone guide](app/README.md) lists the runtime requirements.
