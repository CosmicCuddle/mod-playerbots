# Standalone fixture for the GPLv2 mod-playerbots module.
"""Compile the Vanilla source fixture with the reviewed Playerbots #93 headers."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


DONOR = "1cfa0ff19b0e9aa698aee32ebcb96a619c0e6f73"
HEADERS = (
    "AutoGearArgumentPolicy.h",
    "AutoGearCandidateDomain.h",
    "AutoGearCommandEligibility.h",
    "AutoGearCommandOutcome.h",
    "AutoGearCommandParse.h",
    "AutoGearCommandRoute.h",
    "AutoGearConstraintFill.h",
    "AutoGearMasterSourceIndex.h",
    "AutoGearMasterTier.h",
    "AutoGearProgressionCap.h",
    "AutoGearRndbotTierSync.h",
    "AutoGearScoreFill.h",
    "AutoGearSelectionCap.h",
    "AutoGearSelectionOutcome.h",
    "AutoGearSelectionPlan.h",
    "AutoGearSelectionTypes.h",
    "AutoGearSetSolver.h",
    "AutoGearSlotEnumeration.h",
    "AutoGearSlotPolicy.h",
    "AutoGearSourceAccess.h",
    "AutoGearVariantSolver.h",
    "AutoGearVariantSource.h",
    "AutoGearWeaponDomain.h",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default=os.environ.get("CXX", "c++"))
    args = parser.parse_args()

    test = Path(__file__).resolve().with_name("pb59_autogear_vanilla_source_classification.cpp")
    repo = test.parents[1]
    with tempfile.TemporaryDirectory(prefix="pb59-source-fixture-") as temporary:
        build = Path(temporary)
        include = build / "include"
        include.mkdir()
        for name in HEADERS:
            spec = f"{DONOR}:src/Bot/{name}"
            result = subprocess.run(
                ["git", "show", spec], cwd=repo, capture_output=True, check=False
            )
            if result.returncode:
                parser.exit(1, f"Cannot read {spec}. Fetch Playerbots PR #93 and its blobs first.\n")
            (include / name).write_bytes(result.stdout)

        executable = build / "source_classification.exe"
        for flags in (["-O0"], ["-O2", "-DNDEBUG"]):
            print("Compiling standalone fixture with " + " ".join(flags), flush=True)
            subprocess.run(
                [args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pedantic",
                 *flags, "-I", str(include), str(test), "-o", str(executable)],
                check=True,
            )
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    main()
