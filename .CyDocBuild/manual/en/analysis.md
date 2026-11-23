---
id: analysis
title: Analyze and compare files
description: Run the full analysis, examine ranges, interpret signatures and recover file fragments.
section: Guide
parent: overview
order: 10
revision: 3
---

## Run the full analysis {#summary}

Press **F5** or choose **Run full analysis**. CyBinaryLab computes the SHA-256, scans for embedded files, extracts strings, measures entropy and, when the build includes LIEF, inspects the executable. **Overview** then gathers the results:

- **Identification** lists the formats recognized at the start of the file and warns when the extension does not match the content.
- **Evidence** gives the size and the SHA-256, with **Copy** to record it.
- **Analyses** shows which analysis has run, with **Run** or **Open** for each one.
- **Key findings** summarizes validated artifacts, high-entropy data, URLs and paths found in the strings, executable details and differences.
- **Entropy profile** shows the whole file; click it to show those bytes.

Every analysis page has a **Scope** switch. Choose **Selection** to limit the analyses to the bytes selected in the hex view, for example one partition of a disk image.

## Inspect bytes {#hex}

**Hex view** scrolls through the whole file. Click a byte, drag to select a range, or hold **Shift** to extend the selection; the arrow keys, **Page Up**, **Page Down**, **Home** and **End** move the cursor. Type an offset in the toolbar field, in hexadecimal or in decimal after `#`, and press **Enter**.

To find bytes, choose **Hex**, **Text** or **UTF-16** and type the pattern, for example `50 4B ?? ?4`. `??` matches any byte, and either nibble can be a wildcard, as in `?4` or `4?`. Move between matches with **F3** and **Shift+F3**. Matches, detected artifacts and differences are highlighted in the bytes and marked along the scroll bar. Right-click the selection to copy it, search for it, limit the analyses to it or export it.

The **inspector** decodes the bytes at the start of the selection as 8- to 64-bit integers, floating-point values, binary, Unix time, DOS date, FILETIME and GUID, in the byte order you choose. Click a value to copy it. It also decodes the selection as ASCII, UTF-8 or UTF-16 text and tells which executable section, artifact or structure field contains it. Record the source and offset when reporting a match.

## Identify and compare {#identify}

**Artifacts** lists the file signatures found anywhere in the evidence. A **Validated structure** status means the bytes were parsed as a complete PNG, BMP, WAV or ZIP file; **Signature only** is a lead to confirm. **Structure** shows the fields of the validated artifacts. Click a row: its bytes appear in the hex pane below the list, without leaving the page.

**Strings** lists readable ASCII text with its kind (URL, path, e-mail, registry key, module); filter it and raise the minimum length to reduce noise. **Entropy** draws the entropy per window and lists the regions above 7.5 bits per byte. High entropy can come from compression or encryption, so combine it with format and structure evidence.

Select **Contents** next to a validated ZIP to list its members, then **Extract…** to save one: CyBinaryLab decompresses it and checks its CRC. In builds with qpdf, **Attachments** next to a PDF lists its embedded files.

With two sources open, **Compare** lists the replacements, insertions and deletions, and previews the bytes of the selected difference on both sides. Consider the offsets in both sources when reporting a change.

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
