#!/usr/bin/env python3
"""Generate a temporary mod.json for a Geode/GD build profile.

This tool never changes the checked-in v0.4.1 metadata unless --in-place is
explicitly supplied. CI jobs use --in-place on their disposable checkout.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MATRIX_FILE = ROOT / "release-targets.json"
SOURCE_FILE = ROOT / "mod.json"
VERSION_RE = re.compile(r"^v\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?$")


def load_matrix() -> dict:
    return json.loads(MATRIX_FILE.read_text(encoding="utf-8"))


def make_metadata(gd_version: str, mod_version: str) -> dict:
    matrix = load_matrix()
    tracks = matrix["gameTracks"]
    if gd_version not in tracks:
        raise ValueError(f"Unsupported GD track {gd_version!r}; choose one of: {', '.join(tracks)}")
    if not VERSION_RE.fullmatch(mod_version):
        raise ValueError("Mod version must be a Geode semver such as v0.4.2")

    metadata = json.loads(SOURCE_FILE.read_text(encoding="utf-8"))
    metadata["geode"] = tracks[gd_version]["geode"]
    # Geode metadata declares GD compatibility per platform, not per CPU ABI.
    gd_keys = sorted({platform["gdKey"] for platform in matrix["platforms"].values()})
    metadata["gd"] = {key: gd_version for key in gd_keys}
    metadata["version"] = mod_version
    return metadata


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gd-version", required=True, help="One configured GD track, e.g. 2.2091")
    parser.add_argument("--mod-version", required=True, help="Unique Geode version for this GD track, e.g. v0.5.0")
    destination = parser.add_mutually_exclusive_group(required=True)
    destination.add_argument("--output", type=Path, help="Write a generated mod.json to this path")
    destination.add_argument("--in-place", action="store_true", help="Replace mod.json in this checkout (intended for CI)")
    args = parser.parse_args()

    try:
        metadata = make_metadata(args.gd_version, args.mod_version)
        target = SOURCE_FILE if args.in_place else args.output
        assert target is not None
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(json.dumps(metadata, indent=4, ensure_ascii=False) + "\n", encoding="utf-8")
    except (OSError, KeyError, ValueError, json.JSONDecodeError) as exc:
        print(f"prepare_target_metadata: {exc}", file=sys.stderr)
        return 2

    print(
        f"Prepared {target} for GD {args.gd_version}, Geode {metadata['geode']}, "
        f"mod {metadata['version']}; platform targets: {', '.join(metadata['gd'])}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
