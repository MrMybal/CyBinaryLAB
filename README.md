<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">User manual</a><br>
      <a href="https://github.com/MrMybal/CyBinaryLAB">Repository</a><br><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>CyBinaryLab</strong></td>
    <td width="300" align="right" valign="top">
      <sub>License</sub><br><a href="LICENSE"><strong>MIT</strong></a><br>
      <sub>Version</sub><br><a href="VERSION.md"><strong>0.5.2</strong></a>
    </td>
  </tr>
</table>

# CyBinaryLab

CyBinaryLab is a C++20 library and desktop workspace for file and binary forensics. Identify a file from its bytes, inspect exact ranges, recover embedded artifacts and compare evidence.

## Choose an integration

| Component | Use it for |
|---|---|
| `CyBinaryLab::CyBinaryLab` | Offline analysis of files, buffers, slices and reconstructed ranges through `ByteSource`. |
| `CyBinaryLab::UI` | Reusable [CyUI panels](ui/README.md) for hex inspection, triage, artifacts, comparison and executable analysis. |
| `CyBinaryLabApp` and `CyBinaryLabMcp` | [Standalone workspace](app/README.md), local evidence chat and a CyToolsCore MCP server over stdio. |

The engine includes signature matching, PNG/BMP/WAV and ZIP/ZIP64 carving, fragment reconstruction, wildcard hex search, value inspection, byte-level diffs, entropy and bit-plane analysis. It also reads MBR/GPT partition tables and FAT volumes (deleted files included), computes MD5, SHA-1 and SHA-256, runs YARA rules (a native subset) and flags suspicious executable indicators. The bundled PRONOM catalogue supports PUID and extension lookups. Full DROID matching uses a local Java and DROID installation.

Enable LIEF and Capstone to inspect PE, ELF and Mach-O images and disassemble executable sections with file offsets and virtual addresses. PDF attachments and JPEG coefficient analysis also have optional backends. The [sample corpus](tests/corpus/LIRE-MOI.md) includes French test documents, a file with a changed extension and Caesar-style cipher exercises.

---

## Installation

Use CMake 3.21+ and a C++20 compiler for the library. For the desktop application, use CMake 3.24+ and the dependencies in the [standalone build guide](app/README.md). To read the manual offline, open `Documentation/Documentation.html` in the checkout or use **Help → User manual** in the desktop application.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix out/cybinarylab
```

Pass the installation prefix to `CMAKE_PREFIX_PATH` in the consuming project.

```cmake
find_package(CyBinaryLab 0.5 CONFIG REQUIRED)
target_link_libraries(my_application PRIVATE CyBinaryLab::CyBinaryLab)
```

The [library reference](docs/library.fr.md) in French includes API examples, backend configuration and limits for carving and disassembly. See the [version notes](VERSION.md) for platform validation and compatibility.

## Downloads — 0.5.2

Download from the [0.5.2 release](https://github.com/MrMybal/CyBinaryLAB/releases/tag/v0.5.2):

| System | Installer | Portable |
|---|---|---|
| Windows x64 | [EXE setup](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-win-x64-setup.exe) | [Complete ZIP](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-win-x64-portable.zip) |
| Linux x64 · Ubuntu 24.04+ | [RUN setup](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-linux-x64-setup.run) · [DEB package](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-linux-x64.deb) | [Complete ZIP](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-linux-x64-portable.zip) |

Verify downloads against `SHA256SUMS.txt` from that release. Trust explicitly uses GitHub, HTTPS and SHA-256, without a cryptographic release signature. The distribution repository is public: downloads and manual in-app update checks require no GitHub authentication. Automatic checks remain disabled in these unchanged binaries; use **Help → Check for updates…**. No token is embedded.

**Coming from 0.5.0 or an Ed25519 build?** Ordinary updates reject the trust-mode change. Follow the [data-preserving migration](Documentation/Documentation.html#/en/overview/updates): close and back up the application data, uninstall the old installation keeping data, then install 0.5.2 afresh. For portable copies, extract into a separate folder and transfer only `UserData/`.

Windows EXE and Linux RUN installers propose a folder named **CyBinaryLab**: `%LOCALAPPDATA%/Programs/CyBinaryLab` on Windows and `~/.local/opt/CyBinaryLab` on Linux. You can choose another writable destination in setup; Program Files is not required. The DEB package keeps its APT-managed system location; choose RUN if you need a custom Linux folder.

See [installation and relocation](Documentation/Documentation.html#/en/overview/workspace) before changing an installed folder.

## Documentation

Release packages are prepared for Windows x64 and Linux x64: `*-setup.exe` / `*-setup.run` / `*.deb` for installation and `*-portable.zip` for an extracted copy. Start the portable application from `bin/`; its settings, cases and conversations stay in `UserData/`. The Linux build targets Ubuntu 24.04 or newer, with libcurl and an X11 or Wayland desktop. See [installation and portable use](Documentation/Documentation.html#/en/overview/workspace).

The complete [English manual](Documentation/Documentation.html#/en/overview) and [French manual](Documentation/Documentation.html#/fr/overview) use **CyDoc 0.2.0** ([9837f81](https://github.com/MrMybal/CyDoc/tree/9837f81)). Open the HTML locally, or press **F1** in the application. Keep the complete `Documentation/` folder together; reading requires no Node.js or web server.

| Start here | Guide |
|---|---|
| First investigation | [Identify a disguised PDF, bookmark its header and export a report](Documentation/Documentation.html#/en/quickstart) |
| Daily tasks | [Analyze and compare](Documentation/Documentation.html#/en/analysis) · [Manage a case](Documentation/Documentation.html#/en/case) |
| Connections and integration | [AI chat](Documentation/Documentation.html#/en/chat) · [MCP](Documentation/Documentation.html#/en/mcp) · [C++20 and CyUI](Documentation/Documentation.html#/en/library) |
| Something went wrong | [Troubleshooting](Documentation/Documentation.html#/en/troubleshooting) |

Documentation sources and generation instructions are in [.CyDocBuild/](.CyDocBuild/README.md). Assistant guidance stays separate in [DocAI.md](Documentation/DocAI.md).

---

## License

CyBinaryLab is available under the [MIT License](LICENSE).

| Component | License or notice | Use |
|---|---|---|
| miniz, PicoSHA2, pugixml | [MIT](third_party/miniz/LICENSE) · [PicoSHA2](third_party/picosha2/LICENSE) · [pugixml](third_party/pugixml/LICENSE.md) | Bundled DEFLATE, SHA-256 and XML support |
| PRONOM data and DROID | [PRONOM data notice](data/pronom/NOTICE.md) · [DROID BSD-3-Clause](https://github.com/digital-preservation/droid/blob/develop/LICENSE) | Bundled format catalogue and external signature engine |
| LIEF, Capstone | [Apache-2.0](third_party/lief/LICENSE.txt) · [BSD-3-Clause](third_party/capstone/LICENSE.TXT) · [LLVM notice](third_party/capstone/LICENSE_LLVM.TXT) | Optional executable analysis |
| qpdf, libjpeg | [Apache-2.0](https://qpdf.readthedocs.io/en/stable/license.html) · [libjpeg-turbo notices](https://github.com/libjpeg-turbo/libjpeg-turbo/blob/3.1.3/LICENSE.md) | Optional PDF and JPEG backends. This software is based in part on the work of the Independent JPEG Group. |
| SDL3, CyUI, CyToolsCore, CyMCPSDK | [SDL zlib](https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt) · [CyUI MIT](https://github.com/MrMybal/CyUI/blob/1e9ed1f5fb6981fb54644184766c44a3cb93691e/LICENSE) · [CyToolsCore MIT](https://github.com/MrMybal/CyToolsCore/blob/main/LICENSE) · [CyMCPSDK MIT](https://github.com/MrMybal/CyMCPSDK/blob/main/LICENSE) | Optional desktop application. The installation includes the runtime notices in `LICENCES/`. |
| CyDoc | [MIT](Documentation/DocData/assets/CyDoc-LICENSE.txt) | Offline manual reader |
