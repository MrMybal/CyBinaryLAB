---
id: analysis
title: Analyze and compare files
description: Run the full analysis, examine ranges, interpret signatures and recover file fragments.
section: Guide
parent: overview
order: 10
previous: quickstart
next: case
revision: 4
---

Start with the whole file, then narrow the scope when a finding needs closer inspection. Keep the source, offset and length with each observation. [The first-analysis tutorial](doc:quickstart) demonstrates the complete route to a report.

## Run the full analysis {#summary}

Press **F5** or choose **Run full analysis**. CyBinaryLab computes missing whole-file digests, reads the partition table if needed, scans for embedded files, extracts strings, measures entropy and, when the build includes LIEF, inspects the executable. It also compares the files when a second source is open. **Overview** then gathers the results:

- **Identification** lists the formats recognized at the start of the file and warns when the extension does not match the content.
- **Evidence** gives the size and the SHA-256, with **Copy** to record it.
- **Analyses** shows which analysis has run, with **Run** or **Open** for each one.
- **Key findings** summarizes validated artifacts, high-entropy data, URLs and paths found in the strings, executable details and differences.
- **Entropy profile** shows the whole file; click it to show those bytes.

Where an analysis offers **Scope**, choose **Selection** to inspect only the selected bytes, for example one partition of a disk image. Choose the whole-file scope to return to a complete scan. The initial identification, the partition-table read and the digests queued by **Run full analysis** still cover the whole evidence file.

## Inspect bytes {#hex}

**Hex view** scrolls through the whole file. Click a byte, drag to select a range, or hold **Shift** to extend the selection; use the keyboard to move the cursor. The widget's offset field accepts hexadecimal. Press **Ctrl+G** to enter a hexadecimal offset or a decimal offset prefixed with `#`, then press **Enter**.

To find bytes, choose **Hex**, **Text** or **UTF-16** and type the pattern, for example `50 4B ?? ?4`. `??` matches any byte, and either nibble can be a wildcard, as in `?4` or `4?`. Move between matches with **F3** and **Shift+F3**. Matches, detected artifacts and differences are highlighted in the bytes and marked along the scroll bar. **Selection actions** lets you search for the selection, analyze it, bookmark it or export it. Right-click the bytes for hexadecimal or ASCII copying.

The **inspector** decodes the bytes at the start of the selection as 8- to 64-bit integers, floating-point values, binary, Unix time, DOS date, FILETIME and GUID, in the byte order you choose. Click a value to copy it. It also decodes the selection as ASCII, UTF-8 or UTF-16 text and tells which executable section, artifact or structure field contains it. Record the source and offset when reporting a match.

## Identify and compare {#identify}

**Artifacts** lists the file signatures found anywhere in the evidence. A **Validated structure** status means the bytes were parsed as a complete PNG, BMP, WAV or ZIP file; **Signature only** is a lead to confirm. **Structure** shows the fields of the validated artifacts. Click a row: its bytes appear in the hex pane below the list, without leaving the page.

**Strings** lists readable ASCII text with its kind (URL, path, e-mail, registry key, module); filter it and raise the minimum length to reduce noise. **Entropy** draws the entropy per window and lists the regions above 7.5 bits per byte. High entropy can come from compression or encryption, so combine it with format and structure evidence.

Select **Contents** next to a validated ZIP to list its members, then **Extract…** to save one: CyBinaryLab decompresses it and checks its CRC. In builds with qpdf, **Attachments** next to a PDF lists its embedded files.

## Compare two files {#compare}

1. Open the primary evidence, then choose **File → Compare with file** (**Ctrl+Shift+O**) to open the second source.
2. Open **Compare**, check the two filenames and the **Scope**, then choose **Compare files**. **Run full analysis** also queues this comparison when the second source is present.
3. Select a difference to preview the bytes on both sides. The list distinguishes replacements, insertions and deletions; offsets can differ after realignment.

**Expected result:** the page lists changed ranges or says that the compared ranges are identical. Record both sources and both offsets. If no comparison is available, [check the second source and run state](doc:troubleshooting#comparison).

## Recover and inspect {#recover}

In **Carving**, enter the start offset and length of the area, or choose **Use the selection**, then choose the block size of the medium. The first block must start with a PNG, ZIP, BMP or WAV header. **Recover file** tries the arrangements of the following blocks and lists each rebuilt file with its SHA-256 and the physical ranges it came from.

In **Bit planes**, choose a channel and a bit of a PNG, BMP or WAV file and select **Analyze bit plane**. The page explains each statistic; compare unusual measurements with a suitable reference.

**Executable → Indicators** lists leads worth a closer look: writable and executable sections, packed code, packer names, an entry point outside the code, few imports, and imports grouped by capability such as process injection or networking. Legitimate software raises some of them too.

Builds with LIEF list the sections, imports, symbols and libraries of PE, ELF and Mach-O files in **Executable**. Builds with LIEF and Capstone also decode a code section in **Disassembly**, with file offsets and virtual addresses; select **Disassemble** next to a code section to open it there.

## Run YARA rules {#rules}

**Rules** opens with example rules. Edit them, or choose **Load rules…** to open a `.yar` file, then **Run rules**. Matches list each rule with the strings found; click one to show its bytes. CyBinaryLab implements the common subset of YARA: text strings with `nocase`, `wide`, `ascii` and `fullword`, hex strings with wildcards and bounded jumps, `#a`, `$a at`, `$a in`, `any|all|N of`, `filesize`, `uint8/16/32` and references to earlier rules. Regular expressions, modules and `for` loops are reported as errors with their line number, never ignored.

## Browse disk images {#volumes}

Opening a file reads its partition table. **Volumes** lists the MBR or GPT partitions with their type, start and size; **Open files** reads a FAT12, FAT16 or FAT32 partition. For a single volume image, choose **Read a FAT file system**. The file list includes deleted entries: filter it, show **Deleted only**, click a file to see its bytes and **Export…** it. A deleted file is recovered from contiguous clusters, so check its content. NTFS, exFAT and ext4 are not read yet.

## Export evidence {#export}

Select **Export…** next to a validated artifact or a rebuilt file, or press **Ctrl+E** to export the selection. CyBinaryLab writes the exact bytes to the file you choose and never modifies the evidence. For a rebuilt file, record the SHA-256 shown in **Carving** with the export.

## Follow a finding to its evidence {#workflow}

The graph connects the main tasks. Select a node to read its purpose and open its guide. Use **Explore graph** for panning and zooming; **Escape** leaves exploration. **Text view: nodes and connections** offers the same relationships as a searchable list. Enlarging the graph stays inside the manual window.

```graph
{"id":"investigation-flow","title":"From a lead to a documented finding","nodes":[{"id":"identify","title":"Identify and scan","description":"Recognize the format and run the analyses. A signature is a lead until its structure is checked.","x":0,"y":0,"outputs":[{"id":"next","label":"Finding","type":"exec"}],"link":"doc:analysis#summary"},{"id":"inspect","title":"Inspect the bytes","description":"Check the structure, source offset and length. High entropy alone does not establish encryption.","x":310,"y":0,"inputs":[{"id":"in","label":"Lead","type":"exec"}],"outputs":[{"id":"save","label":"Record","type":"exec"},{"id":"extract","label":"Extract","type":"exec"}],"link":"doc:analysis#hex"},{"id":"export","title":"Export an artifact","description":"Save validated content or selected bytes, preserving the origin and any reconstruction ranges.","x":620,"y":180,"inputs":[{"id":"in","label":"Bytes","type":"exec"}],"outputs":[{"id":"next","label":"Record","type":"exec"}],"link":"doc:analysis#export"},{"id":"case","title":"Document the case","description":"Bookmark the range, explain the finding and export a report of the analyses actually run.","x":930,"y":0,"inputs":[{"id":"in","label":"Finding","type":"exec"}],"link":"doc:case#report"}],"links":[{"from":["identify","next"],"to":["inspect","in"]},{"from":["inspect","save"],"to":["case","in"]},{"from":["inspect","extract"],"to":["export","in"]},{"from":["export","next"],"to":["case","in"]}]}
```
