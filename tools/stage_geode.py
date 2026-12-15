#!/usr/bin/env python3
"""Copy the single .geode emitted by one build action to a stable path."""
from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True, type=Path, help="Build output directory")
    parser.add_argument("--output", required=True, type=Path, help="Staged .geode filename")
    args = parser.parse_args()

    packages = sorted(args.source.rglob("*.geode")) if args.source.exists() else []
    if len(packages) != 1:
        print(f"Expected exactly one .geode below {args.source}, found {len(packages)}", file=sys.stderr)
        return 2
    args.output.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(packages[0], args.output)
    print(f"Staged {packages[0]} -> {args.output} ({args.output.stat().st_size:,} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
