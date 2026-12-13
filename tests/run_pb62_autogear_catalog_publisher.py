#!/usr/bin/env python3
"""Test the publisher and native adapter with the pinned Core value-type declarations."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


TESTS = Path(__file__).resolve().parent
BOT = TESTS.parent / "src/Bot"
CORE_PIN = "beb8522599a8bfcf85a03cc4fd3297d8d567cb35"


def core_file(core, relative):
    return subprocess.check_output(
        ["git", "-C", str(core), "show", f"{CORE_PIN}:src/server/game/{relative}"],
        encoding="utf-8",
    )


def struct(source, name):
    begin = source.index(f"\nstruct {name}\n") + 1
    return source[begin:source.index("\n};", begin) + 3]


def core_headers(core, directory):
    for name in ("CatalogStartupSources.h", "CatalogPlacements.h", "CatalogAcquisition.h", "CatalogLoadStatus.h"):
        (directory / name).write_text(core_file(core, f"Loot/{name}"), encoding="utf-8")
    types = core_file(core, "Globals/ObjectMgr.h")
    files = {
        "Define.h": """#pragma once
#include <cstdint>
using uint8=std::uint8_t; using uint16=std::uint16_t; using uint32=std::uint32_t;
using uint64=std::uint64_t; using int16=std::int16_t; using int32=std::int32_t;
""",
        "LootMgr.h": '#pragma once\n#include "Define.h"\n' + struct(core_file(core, "Loot/LootMgr.h"), "LootCatalogRow"),
        "DBCStores.h": """#pragma once
#include "Define.h"
inline uint64 fixtureDbcGeneration = 1;
inline uint64 GetCatalogAcquisitionDbcGeneration() { return fixtureDbcGeneration; }
""",
        "SpellMgr.h": """#pragma once
#include "Define.h"
struct SpellMgr
{
    uint64 generation = 1;
    uint64 GetCatalogSpellGeneration() const { return generation; }
};
inline SpellMgr fixtureSpells;
inline SpellMgr* sSpellMgr = &fixtureSpells;
""",
        "ObjectMgr.h": f"""#pragma once
#include "CatalogAcquisition.h"
#include "CatalogPlacements.h"
#include "SpellMgr.h"
constexpr auto MAX_ITEM_EXTENDED_COST_REQUIREMENTS = 5;
{struct(types, "OrdinaryVendorOffer")}
{struct(types, "CreatureDefaultTrainerCatalogEntry")}
struct ObjectMgr
{{
    std::optional<CatalogPlacements> placement;
    std::optional<CatalogAcquisition> acquisition;
    bool changeGenerationDuringCopy = false;
    auto CopyCatalogPlacements() const {{ return placement; }}
    auto CopyCatalogAcquisition() const
    {{
        if (changeGenerationDuringCopy)
            ++sSpellMgr->generation;
        return acquisition;
    }}
}};
inline ObjectMgr fixtureObjects;
inline ObjectMgr* sObjectMgr = &fixtureObjects;
""",
        "core_startup.cpp": """#include "CatalogStartupSources.h"
std::shared_ptr<CatalogStartupSources const> GetCatalogStartupSources() { return coreStartup; }
""",
    }
    for name, content in files.items():
        (directory / name).write_text(content, encoding="utf-8")
    startup = directory / "CatalogStartupSources.h"
    header = startup.read_text(encoding="utf-8")
    guard = header.rindex("#endif")
    startup.write_text(header[:guard] +
        "inline std::shared_ptr<CatalogStartupSources const> coreStartup;\n\n" + header[guard:], encoding="utf-8")


def run(cxx, flags, output, test, extra=()):
    native = "native" in test
    sources = [str(BOT / "AutoGearCatalogPublisher.cpp")]
    if native:
        sources.append(str(BOT / "AutoGearNativeCatalog.cpp"))
    subprocess.run([cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pedantic", *flags, "-I", str(BOT),
                    *sources, str(TESTS / f"pb62_autogear_{test}.cpp"), *extra, "-o", str(output)], check=True)
    subprocess.run([str(output)], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--core-dir", type=Path, required=True)
    parser.add_argument("--cxx", default=os.environ.get("CXX", "c++"))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="autogear-catalog-publisher-") as scratch:
        temp = Path(scratch)
        core_headers(args.core_dir, temp)
        suffix = ".exe" if os.name == "nt" else ""
        for mode, flags in (("debug", ("-O0",)), ("release", ("-O2", "-DNDEBUG"))):
            print(f"Testing catalogue publisher and native boundaries with {' '.join(flags)}", flush=True)
            run(args.cxx, flags, temp / f"publisher-{mode}{suffix}", "catalog_publisher")
            run(args.cxx, flags, temp / f"missing-core-{mode}{suffix}", "native_catalog")
            run(args.cxx, flags, temp / f"pinned-core-{mode}{suffix}", "native_catalog",
                ("-DTEST_PINNED_CORE", "-I", str(temp), str(temp / "core_startup.cpp")))


if __name__ == "__main__":
    main()
