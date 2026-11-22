# CyBinaryLab 0.5.0

[Français](VERSION.fr.md)

- C++20 library for signature matching, carving, fragment recovery, hex inspection, PRONOM and optional executable disassembly.
- Reusable CyUI panels, plus a separate standalone workspace with per-evidence chat history and a CyToolsCore 0.14.1 MCP companion.
- English and French offline manuals with an in-app help entry.

Recompile clients built against 0.4 with the 0.5 headers. The executable analysis structures expose section executability and instruction byte order. External MCP clients submit `op_*` jobs and read results with `cy_get_job`.

The current desktop build was verified on Windows x64. Optional analyzers are available when their dependencies are compiled in. The [standalone guide](app/README.md) lists the runtime requirements.
