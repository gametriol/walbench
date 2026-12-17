#!/usr/bin/env python3
"""Run walbench GoogleTest binaries and emit a deterministic JSON pass/fail summary."""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify walbench test binaries")
    parser.add_argument("--build-dir", type=Path, default=Path("build"))
    args = parser.parse_args()

    binaries = [
        args.build_dir / "test_kv_basic",
        args.build_dir / "test_fault_injection",
    ]
    results = []
    overall_passed = True

    with tempfile.TemporaryDirectory() as tmp:
        for idx, bin_path in enumerate(binaries):
            json_out = Path(tmp) / f"gtest_{idx}.json"
            proc = subprocess.run(
                [str(bin_path), f"--gtest_output=json:{json_out}"],
                capture_output=True,
                text=True,
                check=False,
            )
            passed = proc.returncode == 0
            if not passed:
                overall_passed = False

            suite_summary = {
                "binary": bin_path.name,
                "exit_code": proc.returncode,
                "passed": passed,
                "tests": [],
            }
            if json_out.is_file():
                data = json.loads(json_out.read_text(encoding="utf-8"))
                for suite in data.get("testsuites", []):
                    for tc in suite.get("testsuite", []):
                        suite_summary["tests"].append(
                            {
                                "name": f"{suite['name']}.{tc['name']}",
                                "status": "PASSED" if not tc.get("failures") else "FAILED",
                            }
                        )
            results.append(suite_summary)

    print(json.dumps({"overall_passed": overall_passed, "suites": results}, indent=2))
    return 0 if overall_passed else 1


if __name__ == "__main__":
    sys.exit(main())
