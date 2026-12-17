# Challenge 02: Compaction Resurrects Deleted Keys Across Rotated Segments

## Problem Statement
When a WAL segment is rotated (`rotate_segment()`), an older frozen segment (`<wal>.0`) may contain `PUT` records for keys that were subsequently deleted in the active WAL.

## Symptoms
Calling `compact()` and then reopening the database causes previously deleted keys to reappear when `open()` replays segments.

## Requirements
- Ensure `compact()` never drops delete tombstones in a way that allows older segments to resurrect deleted keys on subsequent recovery.
