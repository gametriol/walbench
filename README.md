# walbench

A crash-safe **C++20** Write-Ahead Log (WAL) Key-Value Engine, deterministic fault-injection verifier, and reproducible coding-challenge suite with **ASan/UBSan** and **GoogleTest**.

---

## Binary Record Layout

Every WAL record is little-endian and self-framing with an IEEE 802.3 CRC32 trailer:

```
+----------+---------+------+----------+---------+---------+-----------+-----------+--------+
| Magic    | Version | Op   | Reserved | KeyLen  | ValLen  | Key Bytes | Val Bytes | CRC32  |
| 4 bytes  | 1 byte  | 1 B  | 2 bytes  | 4 bytes | 4 bytes | KeyLen B  | ValLen B  | 4 B    |
| "WAL1"   |   1     | 1/2  |    0     | uint32  | uint32  |  UTF-8    |  raw      | uint32 |
+----------+---------+------+----------+---------+---------+-----------+-----------+--------+
|<----------------------- 16-byte Header ----------------->|<---- Payload ------->|<- 4 B ->|
```

- **Op**: `1 = PUT`, `2 = DELETE` (tombstone, `ValLen = 0`).
- **CRC32**: Computed over `[Header (16B) + Key Bytes + Val Bytes]` with zero external crypto dependencies.
- **Bounds**: `kMaxKeyBytes = 64 KiB`, `kMaxValueBytes = 1 MiB`.

### Crash-Recovery Guarantees & Limits
- **Partial Tail Recovery**: On `open()`, if the final record is truncated mid-header or mid-payload (`DecodeStatus::PartialTail`), `WalKvEngine` truncates the WAL to the exact end offset of the last valid record without losing committed data.
- **Corrupt Records**: Bad magic, unsupported version/op, out-of-bounds lengths, or CRC32 mismatches are rejected cleanly (`DecodeStatus::Corrupt`).
- **Segment-Aware Compaction**: `rotate_segment()` freezes `<wal>.0` and opens a fresh active WAL. `compact()` merges all live state into a temporary file, `fsync()`s, removes `<wal>.0`, and atomically renames over `<wal>`, preventing deleted keys from resurrecting.

---

## Project Layout

```
walbench/
├── include/walbench/       # crc32.hpp, wal_format.hpp, kv_engine.hpp
├── src/                    # crc32.cpp, wal_format.cpp, kv_engine.cpp
├── tests/                  # test_kv_basic.cpp, test_fault_injection.cpp
├── verifier/
│   ├── run_verify.py       # Runs test binaries and emits deterministic JSON summary
│   └── check_challenges.sh # Validates buggy -> fail and solution -> pass under ASan/UBSan
├── challenges/
│   ├── challenge_01_partial_tail/
│   └── challenge_02_compaction_tombstone/
├── Dockerfile              # Pinned ubuntu:24.04 + GCC + CMake + Ninja + libgtest-dev (non-root)
└── .github/workflows/ci.yml
```

---

## Building & Running (Linux)

```bash
# 1. Configure & build with ASan + UBSan (-Wall -Wextra -Wpedantic -Werror)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DWALBENCH_ENABLE_SANITIZERS=ON
cmake --build build -j$(nproc)

# 2. Run GoogleTest suite under ASan/UBSan
ctest --test-dir build --output-on-failure

# 3. Emit deterministic JSON verification summary
python3 verifier/run_verify.py --build-dir build

# 4. Validate both challenge bundles (buggy fails, solution passes under ASan/UBSan)
chmod +x verifier/check_challenges.sh
./verifier/check_challenges.sh

# 5. Build & run inside Docker (offline, non-root)
docker build -t walbench:latest .
docker run --rm --network none walbench:latest
```
