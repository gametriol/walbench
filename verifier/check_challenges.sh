#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CHALLENGES=(
    "challenge_01_partial_tail"
    "challenge_02_compaction_tombstone"
)

for ch in "${CHALLENGES[@]}"; do
    echo "=== Verifying $ch ==="
    CH_DIR="$REPO_ROOT/challenges/$ch"
    TMP_DIR="$(mktemp -d)"
    trap 'rm -rf "$TMP_DIR"' EXIT

    cp -r "$REPO_ROOT/." "$TMP_DIR/work"
    rm -rf "$TMP_DIR/work/build" "$TMP_DIR/work/build-asan" "$TMP_DIR/work/build-rel"
    cd "$TMP_DIR/work"

    git apply "$CH_DIR/buggy.patch"
    git apply "$CH_DIR/tests.patch"

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DWALBENCH_ENABLE_SANITIZERS=ON >/dev/null
    cmake --build build -j"$(nproc)" >/dev/null

    if ctest --test-dir build --output-on-failure >/dev/null 2>&1; then
        echo "[FAIL] $ch: expected buggy.patch + tests.patch to FAIL, but it passed!"
        exit 1
    fi
    echo "  [OK] buggy + tests failed as expected"

    git apply "$CH_DIR/solution.patch"
    cmake --build build -j"$(nproc)" >/dev/null
    ctest --test-dir build --output-on-failure
    echo "  [OK] solution.patch passed cleanly under ASan/UBSan"

    rm -rf "$TMP_DIR"
    trap - EXIT
done

echo "[PASS] All walbench challenges verified."
