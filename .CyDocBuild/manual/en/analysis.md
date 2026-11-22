---
id: analysis
title: Analyze and compare files
description: Examine ranges, interpret signatures and recover file fragments.
section: Guide
parent: overview
order: 10
revision: 1
---

## Inspect bytes {#hex}

In **Hex**, select the bytes you want to inspect. The value inspector interprets the selection as integers, floating-point values or text. Choose the appropriate byte order for multibyte values. Search for a signature such as `50 4B ?? ?4`. An entire byte is optional with `??`, and either nibble can be a wildcard, as in `?4` or `4?`.

Record the source and offset when reporting a match. An offset inside a slice starts at the beginning of that slice. Annotations connect detected structure fields to the corresponding byte ranges.

## Identify and compare {#identify}

Use **Triage** to review format signatures, entropy and readable ASCII strings. Confirm a candidate in **Artifacts** before treating its byte range as a recovered file. High entropy can come from compression or encryption, so combine it with format and structure evidence.

With two sources open, use **Comparison** to compare ranges. The diff describes replacements, insertions and deletions. Consider the offsets in both sources when reporting a change.

## Recover and inspect {#recover}

For fragment recovery, choose **Analysis → Fragment recovery**. Enter the starting offset, search area and block size so the first block starts with a supported file header. Check the recovered source ranges and their order under **Artifacts**.

Use **Analysis → Bit-plane statistics** to examine a chosen sample channel and bit plane in supported images or WAV files. Compare unusual measurements with a suitable reference. Builds with LIEF can list PE, ELF and Mach-O sections, imports and symbols. Builds with LIEF and Capstone can also show decoded instructions with file offsets and virtual addresses.
