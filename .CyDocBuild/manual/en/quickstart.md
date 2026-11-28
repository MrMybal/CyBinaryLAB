---
id: quickstart
title: Your first file analysis
description: Identify a disguised file, inspect its signature and save a finding in an HTML report.
section: Guide
parent: overview
order: 5
previous: overview
next: analysis
revision: 1
---

By the end of this tutorial, you will have identified a file whose extension is misleading, bookmarked its header and exported a report. You do not need an AI model or an optional analysis backend.

## Prepare a sample {#prepare}

Have the desktop application available and a writable folder for your report. In a source checkout, use `tests/corpus/formats/extension_changee.txt`. It is a PDF with a `.txt` extension. If you only have an installed application, use a copy of a small PDF and change the copy's extension to `.txt`.

Keep the original file available throughout the exercise. The application reads it; the case and report are saved separately.

```diagram
{"type":"flow","title":"Your first investigation","description":"Open the sample, inspect its bytes, then retain the finding in a case report.","nodes":[{"id":"open","label":"Open and identify","x":20,"y":20,"width":180,"link":"doc:quickstart#investigate"},{"id":"inspect","label":"Inspect and bookmark","x":270,"y":20,"width":180,"link":"doc:quickstart#record"},{"id":"report","label":"Export the report","x":520,"y":20,"width":180,"link":"doc:case#report"}],"edges":[{"from":"open","to":"inspect"},{"from":"inspect","to":"report"}]}
```

## Identify and inspect {#investigate}

```steps
{"items":[{"title":"Open the sample","body":"Press **Ctrl+O** and choose the `.txt` sample. Wait for the initial jobs to finish, then open **Overview**.","result":"Identification recognizes PDF content and reports an extension mismatch. The file size and digests are visible for this small sample.","troubleshooting":"If the format is different, check that you chose the intended sample. For a missing digest or an unfinished job, see [analysis troubleshooting](doc:troubleshooting#analysis)."},{"title":"Inspect the signature","body":"Open **Hex view**, press **Ctrl+G** and go to offset `0`. Select the first five bytes.","result":"The bytes are `25 50 44 46 2D`, or `%PDF-` as ASCII. The following bytes give the PDF version. The inspector shows the selected offset and length.","troubleshooting":"If the bytes differ, return to **Overview** and check the open filename. See [offset entry](doc:troubleshooting#offsets) if you land in the wrong place."},{"title":"Run the full analysis","body":"Choose the whole-file scope and press **F5**. Let the queue finish, then open **Artifacts** and select the PDF result.","result":"Selecting the signature result displays its bytes. **Signature only** is expected for PDF because native complete-file validation covers other formats. **Strings** and **Entropy** also show their results.","troubleshooting":"If no result appears, check the selected scope and wait for the queue. See [validation and backend limits](doc:troubleshooting#backends) before interpreting a signature as a complete recovered file."}]}
```

An extension mismatch tells you that the filename disagrees with the content. It does not establish malicious intent. A signature identifies a candidate format; validating its structure gives stronger evidence.

## Record and share the finding {#record}

```steps
{"items":[{"title":"Bookmark the header","body":"Select the first five bytes again and press **Ctrl+B**. In **Case → Bookmarks**, select the bookmark, set its label to `PDF header`, add a note explaining the extension mismatch and choose **Save the bookmark**.","result":"The case lists the bookmark at offset `0` with length `5` and your note.","troubleshooting":"If bookmarking is unavailable, check that a byte range is selected. [The case guide](doc:case#bookmarks) describes the other entry points."},{"title":"Export and read the report","body":"Fill in the case details, then choose **Export report…** and save to your report folder. Open the saved HTML in a browser.","result":"The report contains the evidence name, digests, analysis findings and your bookmark note. It opens as a standalone file.","troubleshooting":"If a result is missing, complete the corresponding analysis and export a new report. See [report troubleshooting](doc:troubleshooting#report)."}]}
```

Continue with [analysis and comparison](doc:analysis), [case management](doc:case), or [AI chat](doc:chat). To compare two versions of a document, open the second file and follow [Compare two files](doc:analysis#compare).
