---
id: case
title: Keep a case and export a report
description: Bookmark byte ranges, take notes, follow the timeline and share an HTML report.
section: Guide
parent: overview
order: 15
revision: 1
---

## Case details {#details}

Open the **Case** page. Type the **Case number**, the **Examiner** and any **Notes**: CyBinaryLab saves them as soon as you leave the field. **Opened** shows when the evidence was first opened in this case.

Each evidence file has its own case, kept in the `cases` folder of the application preferences (`%LOCALAPPDATA%/CyLabs/CyBinaryLab/cases` on Windows). CyBinaryLab never writes next to the evidence. Reopening the same file restores its case.

## Bookmarks {#bookmarks}

Select bytes and press **Ctrl+B**, choose **Bookmark** in the inspector, or right-click the selection in a hex view and choose **Add a bookmark**. Bookmarks appear in green in the hex view and in the inspector when the cursor is inside one.

In **Case → Bookmarks**, click a bookmark to show its bytes, then edit its **Label** and **Note** and choose **Save the bookmark**. **Delete** removes it.

## Timeline {#timeline}

**Case → Timeline** lists, newest first, everything done with the evidence: opening, digests, each completed analysis with its result, bookmarks, exports with the SHA-256 of the exported file, and reports. The timeline is recorded automatically.

## Export the report {#report}

Choose **Export report…** on the **Case** page or in the **File** menu. The HTML report contains the case details, the evidence identity and digests (MD5, SHA-1, SHA-256), the identified format and PRONOM candidates, the findings of every analysis run, the bookmarks with a hex excerpt and the full timeline. It is written in the interface language, needs no other file, and prints to PDF from any browser.
