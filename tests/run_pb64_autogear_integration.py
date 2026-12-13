#!/usr/bin/env python3
"""Compile the Core capture and Playerbots native adapter together using the Core loader fixture."""

import argparse
import os
from pathlib import Path
import runpy
import subprocess
import tempfile


TESTS = Path(__file__).resolve().parent
BOT = TESTS.parent / "src/Bot"


def check_command_boundaries():
    trainer = (BOT.parent / "Ai/Base/Actions/TrainerAction.cpp").read_text(encoding="utf-8")
    bis = trainer.split("bool BisGearAction::Execute(Event event)", 1)[1].split("bool RemoveGlyphAction", 1)[0]
    plain = trainer.split("bool AutoGearAction::Execute(Event event)", 1)[1]
    for action, error, writer in (
        (bis, "autogear_manual_item_level_unavailable", "RunAutogearFallback"),
        (plain, "autogear_option_requires_keyword", "PlayerbotFactory::DestroyEquippedGear"),
    ):
        guard = action.index("return PreserveUntilNativeAutoGearWriter(botAI);")
        assert action.index(error) < guard < action.index(writer)
        assert action.rindex("#ifdef COSMIC_PB64_NATIVE_AUTOGEAR", 0, guard) < guard < action.index("#endif", guard)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--core-dir", type=Path, required=True)
    parser.add_argument("--cxx", default=os.environ.get("CXX", "c++"))
    args = parser.parse_args()
    check_command_boundaries()
    core_fixture = args.core_dir / "tests/cosmic_catalog_world/run_catalog_world_sources.py"
    materialize = runpy.run_path(str(core_fixture))["materialize_fixture"]
    with tempfile.TemporaryDirectory(prefix="pb64-autogear-native-") as directory:
        scratch = Path(directory)
        materialize(args.core_dir, scratch)
        sources = [
            scratch / "CatalogWorldSources.cpp", scratch / "CoreFixtureState.cpp",
            BOT / "AutoGearNativeCatalog.cpp", BOT / "AutoGearCatalogPublisher.cpp",
            TESTS / "pb64_autogear_integration.cpp",
        ]
        suffix = ".exe" if os.name == "nt" else ""
        for name, flags in (("debug", ["-O0"]), ("release", ["-O2", "-DNDEBUG"])):
            output = scratch / f"pb64-{name}{suffix}"
            subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pedantic", *flags,
                            "-I", str(scratch), "-I", str(BOT), *(str(source) for source in sources),
                            "-o", str(output)], check=True)
            subprocess.run([str(output)], check=True)


if __name__ == "__main__":
    main()
