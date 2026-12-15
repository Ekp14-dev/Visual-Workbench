#!/usr/bin/env python3
"""Combine five single-platform Geode packages into one multi-platform .geode."""
from __future__ import annotations

import argparse
import json
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MATRIX = json.loads((ROOT / "release-targets.json").read_text(encoding="utf-8"))
BASE_METADATA = json.loads((ROOT / "mod.json").read_text(encoding="utf-8"))
PLATFORMS = {
    "win64": ("Win64", ".dll"),
    "macos": ("MacOS", ".dylib"),
    "ios": ("iOS", ".ios.dylib"),
    "android32": ("Android32", ".android32.so"),
    "android64": ("Android64", ".android64.so"),
}


def resolve_package(path: Path) -> Path:
    if path.is_dir():
        matches = sorted(path.rglob("*.geode"))
        if len(matches) != 1:
            raise ValueError(f"Expected exactly one .geode below {path}, found {len(matches)}")
        return matches[0]
    if not path.is_file():
        raise ValueError(f"Build package does not exist: {path}")
    return path


def load_archive(path: Path) -> tuple[dict, dict[str, bytes]]:
    try:
        with zipfile.ZipFile(path) as archive:
            bad_member = archive.testzip()
            if bad_member:
                raise ValueError(f"Corrupt member {bad_member!r} in {path}")
            names = [name for name in archive.namelist() if not name.endswith("/")]
            if len(names) != len(set(names)):
                raise ValueError(f"Duplicate file names in package: {path}")
            if "mod.json" not in names:
                raise ValueError(f"Package has no root mod.json: {path}")
            metadata = json.loads(archive.read("mod.json").decode("utf-8"))
            files = {name: archive.read(name) for name in names}
    except zipfile.BadZipFile as exc:
        raise ValueError(f"Invalid .geode ZIP: {path}") from exc
    return metadata, files


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gd-version", required=True, choices=sorted(MATRIX["gameTracks"]))
    parser.add_argument("--output", required=True, type=Path)
    for key in PLATFORMS:
        parser.add_argument(f"--{key}", required=True, type=Path)
    args = parser.parse_args()

    try:
        gd_version = args.gd_version
        expected_geode = MATRIX["gameTracks"][gd_version]["geode"]
        expected_id = BASE_METADATA["id"]
        common_metadata: dict | None = None
        common_files: dict[str, bytes] = {}
        binaries: dict[str, bytes] = {}

        for arg_name, (platform_name, suffix) in PLATFORMS.items():
            package_path = resolve_package(getattr(args, arg_name))
            metadata, files = load_archive(package_path)
            if metadata.get("id") != expected_id:
                raise ValueError(f"Wrong mod ID in {package_path}: expected {expected_id!r}")
            if metadata.get("geode") != expected_geode:
                raise ValueError(
                    f"Wrong Geode version in {package_path}: expected {expected_geode}, got {metadata.get('geode')!r}"
                )
            gd = metadata.get("gd", {})
            if not isinstance(gd, dict) or not gd or any(str(value) != gd_version for value in gd.values()):
                raise ValueError(f"GD compatibility metadata in {package_path} does not consistently target {gd_version}")
            if common_metadata is None:
                common_metadata = metadata
            elif metadata != common_metadata:
                raise ValueError(f"Metadata differs between platform packages: {package_path}")

            binary_candidates = [
                name for name in files
                if Path(name).name == f"{expected_id}{suffix}"
            ]
            if len(binary_candidates) != 1:
                raise ValueError(
                    f"{platform_name} package must contain exactly {expected_id}{suffix}; "
                    f"found {binary_candidates} in {package_path}"
                )
            binary_name = binary_candidates[0]
            if binary_name in binaries:
                raise ValueError(f"Duplicate platform binary path: {binary_name}")
            binaries[binary_name] = files.pop(binary_name)

            for name, content in files.items():
                if name in common_files and common_files[name] != content:
                    raise ValueError(f"Non-binary package file differs between builds: {name}")
                common_files[name] = content

        expected_names = {f"{expected_id}{suffix}" for _, suffix in PLATFORMS.values()}
        if set(binaries) != expected_names:
            raise ValueError(f"Combined package binary set is incomplete: {sorted(binaries)}")
        entries = {**common_files, **binaries}
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(args.output, "w") as output:
            for name in sorted(entries):
                info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED
                info.external_attr = 0o100644 << 16
                output.writestr(info, entries[name], compress_type=zipfile.ZIP_DEFLATED, compresslevel=6)
            bad_member = output.testzip()
            if bad_member:
                raise ValueError(f"Combined package failed ZIP validation at {bad_member!r}")
    except (OSError, KeyError, ValueError, zipfile.BadZipFile, json.JSONDecodeError) as exc:
        print(f"combine_platform_geodes: {exc}", file=sys.stderr)
        return 2

    print(f"Combined 5 platform builds for GD {gd_version}: {args.output} ({args.output.stat().st_size:,} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
