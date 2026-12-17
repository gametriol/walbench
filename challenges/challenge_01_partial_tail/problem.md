# Challenge 01: Partial Tail Truncation Offsets Previous Record

## Problem Statement
During crash recovery, if the final WAL record was only partially written before power loss, `WalKvEngine::open()` must truncate the incomplete tail so subsequent writes append cleanly.

## Symptoms
After recovering from a partial tail write, the immediately preceding committed record becomes unreadable on the next reopen and the WAL file size is smaller than the last valid record boundary.

## Requirements
- Recover all complete records prior to the partial tail.
- Truncate the WAL file to the exact byte offset where the partial tail begins without modifying prior committed records.
