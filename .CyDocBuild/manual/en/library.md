---
id: library
title: Integrate the C++20 library
description: Link the library, use ByteSource and select optional backends.
section: Integration
order: 40
previous: mcp
next: troubleshooting
revision: 3
---

## Build and link {#build}

Use CMake 3.21+ and a C++20 compiler. Build and install the core, then add its installation prefix to the consuming project's `CMAKE_PREFIX_PATH`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake --install build --config Release --prefix out/cybinarylab
```

```cmake
find_package(CyBinaryLab 0.5 CONFIG REQUIRED)
target_link_libraries(my_application PRIVATE CyBinaryLab::CyBinaryLab)
```

The same target works with `add_subdirectory`. A CyUI host can add the separate `ui/` module and link `CyBinaryLab::UI`. The standalone application also needs SDL3 and CyToolsCore. The source checkout's `app/README.md` contains its full build instructions; `ui/README.md` describes panel integration.

## Use sources and ranges {#sources}

`FileSource` reads a file, `MemorySource` reads a buffer, `SliceSource` exposes a subrange, and `FragmentSource` presents physically separate ranges in logical order. Preserve the parent offsets and use `sha256` when recording evidence or a reconstructed artifact.

```cpp
#include <cybinarylab/cybinarylab.hpp>

const cybinarylab::FileSource source(input_path);
const cybinarylab::SignatureScanner scanner;
const auto artifacts = scanner.scan(source, source.extent());
```

The native scanner identifies signatures and validates supported PNG, BMP, WAV, ZIP and ZIP64 structures. `inspect_zip` lists archive entries. Reading or copying an entry verifies its CRC. The packaged PRONOM catalogue supports lookups by PUID or extension. Full DROID signature matching requires Java and a local DROID distribution.

`digests` returns MD5, SHA-1 and SHA-256 in one pass. `inspect_partitions` reads MBR and GPT tables, and `inspect_fat` lists the files of FAT volumes with their source extents, deleted entries included. `RuleSet` runs a native subset of the YARA language, and `assess_executable` turns inspected executables into ranked indicators.

## Enable optional backends {#optional}

Use `CYBINARYLAB_WITH_LIEF` for executable metadata and address mapping, and `CYBINARYLAB_WITH_CAPSTONE` for instruction decoding. Supply each matching CMake package. `CYBINARYLAB_WITH_QPDF` enables PDF attachment inspection and `CYBINARYLAB_WITH_JPEG` enables JPEG coefficient analysis. The base engine works offline. Hosts using optional AI models supply their own model catalogue and download transport.

## Embed the CyUI panels {#ui}

Use CyUI 1.3.0 or later, enable its **HexView** module and link `CyBinaryLab::UI`. The panels share the host's Dear ImGui context. The standalone chat also needs **DocumentViews**. Keep the host, panels and static libraries on a compatible compiler and runtime.

`WorkspaceState` holds navigation and selection; `WorkspaceData` supplies the current source and analysis results. Call `draw_workspace` during rendering, process the returned `Request` outside the frame, then publish results on the rendering thread. Keep the source and all referenced data alive during each draw call. See [optional-backend troubleshooting](doc:troubleshooting#backends) when a panel cannot perform an analysis.
