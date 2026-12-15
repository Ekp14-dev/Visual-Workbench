#!/usr/bin/env python3
"""Bundle the two multi-platform .geode packages into one convenience ZIP.

The .geode files are kept intact and remain separately usable by Geode Index.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MATRIX_FILE = ROOT / "release-targets.json"
BASE_METADATA = json.loads((ROOT / "mod.json").read_text(encoding="utf-8"))
SAFE_VERSION = re.compile(r"[^A-Za-z0-9.+-]+")
REQUIRED_BINARY_SUFFIXES = (
    ".dll",
    ".dylib",
    ".ios.dylib",
    ".android32.so",
    ".android64.so",
)


def read_package(path: Path, expected_id: str) -> tuple[dict, set[str]]:
    if not path.is_file() or path.suffix.lower() != ".geode":
        raise ValueError(f"Not a .geode package: {path}")
    try:
        with zipfile.ZipFile(path) as package:
            try:
                metadata = json.loads(package.read("mod.json").decode("utf-8"))
            except KeyError as exc:
                raise ValueError(f"Package does not contain root mod.json: {path}") from exc
            entries = [name for name in package.namelist() if not name.endswith("/")]
            if len(entries) != len(set(entries)):
                raise ValueError(f"Package contains duplicate file names: {path}")
            names = set(entries)
    except zipfile.BadZipFile as exc:
        raise ValueError(f"Invalid .geode archive: {path}") from exc

    # Match each complete root filename. A simple ``endswith('.dylib')`` check
    # also accepts ``.ios.dylib`` as the macOS binary, hiding a missing target.
    suffixes = {
        suffix for suffix in REQUIRED_BINARY_SUFFIXES
        if f"{expected_id}{suffix}" in names
    }
    missing = set(REQUIRED_BINARY_SUFFIXES) - suffixes
    if missing:
        raise ValueError(f"Package {path} is missing target binaries: {', '.join(sorted(missing))}")
    return metadata, suffixes


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gd2081", required=True, type=Path, help="Universal GD 2.2081 .geode package")
    parser.add_argument("--gd2091", required=True, type=Path, help="Universal GD 2.2091 .geode package")
    parser.add_argument("--output", required=True, type=Path, help="Destination convenience ZIP")
    args = parser.parse_args()

    try:
        matrix = json.loads(MATRIX_FILE.read_text(encoding="utf-8"))
        expected_id = BASE_METADATA["id"]
        packages = [
            ("2.2081", args.gd2081),
            ("2.2091", args.gd2091),
        ]
        seen_versions: set[str] = set()
        validated: list[tuple[str, Path, dict]] = []
        for gd_version, path in packages:
            metadata, suffixes = read_package(path, expected_id)
            if suffixes != set(REQUIRED_BINARY_SUFFIXES):
                raise ValueError(f"Package {path} does not contain every required platform binary")
            expected_geode = matrix["gameTracks"][gd_version]["geode"]
            if metadata.get("id") != expected_id:
                raise ValueError(f"Wrong mod ID in {path}: expected {expected_id!r}")
            if metadata.get("geode") != expected_geode:
                raise ValueError(f"Wrong Geode target in {path}: expected {expected_geode!r}")
            gd_map = metadata.get("gd", {})
            if not gd_map or any(str(value) != gd_version for value in gd_map.values()):
                raise ValueError(f"GD compatibility metadata in {path} does not consistently target {gd_version}")
            version = metadata.get("version")
            if not isinstance(version, str) or not version:
                raise ValueError(f"Missing mod version in {path}")
            if version in seen_versions:
                raise ValueError("The two GD-track packages must use distinct mod versions")
            seen_versions.add(version)
            validated.append((gd_version, path, metadata))

        args.output.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(args.output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as bundle:
            readme = [
                "Visual Workbench — multi-platform build bundle",
                "",
                "Install only the .geode file matching your Geometry Dash version.",
                "The .geode packages should contain the platform binaries produced by the multi-platform build.",
                "",
            ]
            for gd_version, path, metadata in validated:
                safe_version = SAFE_VERSION.sub("_", metadata["version"])
                filename = f"oshi.visual-workbench-GD-{gd_version}-{safe_version}.geode"
                bundle.write(path, filename)
                readme.append(
                    f"GD {gd_version} / Geode {metadata['geode']} / mod {metadata['version']}: {filename}"
                )
            bundle.writestr("README.txt", "\n".join(readme) + "\n")
    except (OSError, KeyError, ValueError, zipfile.BadZipFile, json.JSONDecodeError) as exc:
        print(f"package_dual_gd_release: {exc}", file=sys.stderr)
        return 2

    print(f"Created {args.output} ({args.output.stat().st_size:,} bytes) with 2 versioned .geode packages")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
