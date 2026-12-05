# Changelog

## [0.5.3] - 2026-12-05
<!-- cyinstaller: severity=recommended -->

### Changed

- Upgrade the agent integration to CyMCPSDK 0.8.0 and CyToolsCommunication 0.15.x.
- Enable embedded Code Mode and the on-demand documentation index by default. Keep explicit opt-outs and the legacy direct MCP interface.
- Add category discovery, native paginated result grep, private retained results and explicit lazily read documentation resources.
- Share application-owned CyInsight tracing without recording arguments, scripts, links or results.
- Preserve read-only evidence access, schema validation, cancellation and Windows/Linux/Android support.
- Rebuild Windows and Linux distributions locally with LIEF and Capstone; no GitHub Actions or workflow.

## [0.5.2] - 2026-11-28
<!-- cyinstaller: severity=recommended -->

### Changed

- Packaging clarification (2026-11-29): keep the CyBinaryLab default folder and allow custom destinations; add packaging contract checks and document supported relocation. Repackage the existing validated binaries without changing application version or trust.
- Refresh CyInstaller from its latest published v0.1.0 release and explicitly use GitHub/HTTPS/SHA-256 trust without signing keys.
- Add Linux x64 Debian packages alongside offline Windows EXE/Linux RUN installers and complete portable archives.
- Preserve the permanent application identity and installed/portable data paths; reject portable paths escaping through symbolic links.
- Document manual migration from Ed25519 installations, private-repository update limits and installation choices in English and French.
- Retain CyDoc 0.2.0 navigation, stable links, guided tutorials, troubleshooting and offline diagrams.

## [0.5.1] - 2026-11-28
<!-- cyinstaller: severity=recommended -->

### Changed

- Integrate CyUI 1.3.0 HexView and clarify selection and comparison actions.
- Update the offline reader to CyDoc 0.2.0, preserving existing page IDs and anchors.
- Add a first-investigation tutorial, troubleshooting, accessible diagrams and bilingual reading paths.
- Prepare Windows and Linux x64 offline installers and portable packages.

## [0.5.0] - 2026-11-26
<!-- cyinstaller: severity=recommended -->

### Added

- Windows x64 offline setup and update handoff through CyInstaller.
- Forensic case notes, bookmarks and reports, rule-based scanning, and volume analysis.
