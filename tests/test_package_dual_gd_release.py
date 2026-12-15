"""Regression tests for validating and bundling universal Geode packages."""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.package_dual_gd_release import REQUIRED_BINARY_SUFFIXES, read_package
from tools.prepare_target_metadata import make_metadata


class PackageDualGdReleaseTests(unittest.TestCase):
    def write_package(self, path: Path, gd_version: str, mod_version: str,
                      suffixes: tuple[str, ...] = REQUIRED_BINARY_SUFFIXES) -> dict:
        metadata = make_metadata(gd_version, mod_version)
        with zipfile.ZipFile(path, "w") as archive:
            archive.writestr("mod.json", json.dumps(metadata))
            for index, suffix in enumerate(suffixes):
                archive.writestr(f"{metadata['id']}{suffix}", f"fake binary {index}")
        return metadata

    def test_ios_binary_does_not_satisfy_macos_binary(self) -> None:
        with tempfile.TemporaryDirectory(prefix="vwb-package-test-") as temp_dir:
            path = Path(temp_dir) / "missing-macos.geode"
            suffixes = tuple(suffix for suffix in REQUIRED_BINARY_SUFFIXES if suffix != ".dylib")
            metadata = self.write_package(path, "2.2081", "v0.4.2", suffixes)

            with self.assertRaisesRegex(ValueError, r"\.dylib"):
                read_package(path, metadata["id"])

    def test_two_valid_packages_create_one_dual_gd_bundle(self) -> None:
        with tempfile.TemporaryDirectory(prefix="vwb-package-test-") as temp_dir:
            temp = Path(temp_dir)
            gd2081 = temp / "gd2081.geode"
            gd2091 = temp / "gd2091.geode"
            self.write_package(gd2081, "2.2081", "v0.4.2")
            self.write_package(gd2091, "2.2091", "v0.5.0")
            output = temp / "bundle.zip"

            result = subprocess.run(
                [
                    sys.executable,
                    str(ROOT / "tools/package_dual_gd_release.py"),
                    "--gd2081", str(gd2081),
                    "--gd2091", str(gd2091),
                    "--output", str(output),
                ],
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            with zipfile.ZipFile(output) as bundle:
                names = set(bundle.namelist())
            self.assertIn("oshi.visual-workbench-GD-2.2081-v0.4.2.geode", names)
            self.assertIn("oshi.visual-workbench-GD-2.2091-v0.5.0.geode", names)
            self.assertIn("README.txt", names)


if __name__ == "__main__":
    unittest.main()
