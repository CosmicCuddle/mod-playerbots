# Standalone fixtures for the GPLv2 mod-playerbots module.
"""Compile and run the standalone AutoGear source catalog fixtures."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


FIXTURES = (
    "pb59_autogear_vanilla_source_classification.cpp",
    "pb59_autogear_source_access.cpp",
    "pb59_autogear_loot_projection.cpp",
    "pb60_autogear_vendor_trainer_projection.cpp",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default=os.environ.get("CXX", "c++"))
    args = parser.parse_args()

    tests = Path(__file__).resolve().parent
    include = tests.parent / "src" / "Bot"
    with tempfile.TemporaryDirectory(prefix="pb59-source-fixture-") as temporary:
        executable = Path(temporary) / "source_classification.exe"
        for fixture in FIXTURES:
            for flags in (["-O0"], ["-O2", "-DNDEBUG"]):
                print(f"Compiling {fixture} with {' '.join(flags)}", flush=True)
                subprocess.run(
                    [args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pedantic",
                     *flags, "-I", str(include), str(tests / fixture), "-o", str(executable)],
                    check=True,
                )
                subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    main()
