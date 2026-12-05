# CyBinaryLab 0.5.3

[Français](VERSION.fr.md)

- CyMCPSDK 0.8.0 with embedded Code Mode enabled by default, without Node.js or a helper process.
- On-demand tools, category counts, native result grep with context and pagination over a retained private result.
- Bundled agent guide and complete CyDoc text exposed through a lazy documentation index; no document body is loaded during discovery.
- Shared application-owned CyInsight session with static trace names and no application payloads.
- Explicit no-Code-Mode and direct MCP options, unchanged read-only evidence scope, schemas and cancellation.
- Windows x64 and Linux x64 distributions rebuilt locally with LIEF 1.0.0 and Capstone 5.0.7. qpdf and JPEG remain optional.

Windows and Ubuntu 24.04 x64 (glibc 2.39+) are release targets. The portable agent integration also supports Android ARM64 API 26 with NDK 27.2.
See the [application guide](app/README.md) and [agent guide](app/AgentGuide.md) for configuration and API chains.
