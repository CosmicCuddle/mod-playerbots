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


def extract_command_actions(scratch):
    trainer = (BOT.parent / "Ai/Base/Actions/TrainerAction.cpp").read_text(encoding="utf-8")
    a = trainer.index("static bool IsVerifiedAutoGearRandomBot")
    b = trainer.index("bool RemoveGlyphAction::Execute", a)
    c = trainer.index("static uint32 GetWornItemLevelAverage", b)
    (scratch / "TrainerAutoGearActions.inc").write_text(trainer[a:b] + trainer[c:], encoding="utf-8")


def run_command_actions(cxx, scratch, name, flags, suffix):
    for mode, defined in (("legacy", []), ("protected", ["-DCOSMIC_PB64_NATIVE_AUTOGEAR"])):
        output = scratch / f"commands-{name}-{mode}{suffix}"
        subprocess.run([cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pedantic", *flags, *defined,
                        "-I", str(scratch), str(TESTS / "pb65_autogear_command_actions.cpp"),
                        "-o", str(output)], check=True)
        subprocess.run([str(output)], check=True)


def add_actor_fixture(scratch):
    """Supply read-only actor and progression APIs to the production commander adapter."""
    files = {
        "Item.h": """#pragma once
#include "Define.h"
struct ItemTemplate { uint32 ItemLevel; };
struct Item
{
    ItemTemplate definition;
    explicit Item(uint32 level) : definition{level} {}
    auto const* GetTemplate() const { return &definition; }
};
""",
        "ReputationMgr.h": """#pragma once
#include "Define.h"
#include <unordered_map>
struct Faction;
struct ReputationMgr
{
    std::unordered_map<uint32, int32> values;
    int32 GetReputation(Faction const* faction) const;
    uint32 GetRank(Faction const* faction) const;
};
""",
        "WorldSession.h": """#pragma once
struct Player;
struct WorldSession
{
    Player* player = nullptr;
    bool headless = false, loggingOut = false, loading = false;
    Player* GetPlayer() const { return player; }
    bool IsHeadless() const { return headless; }
    bool PlayerLogout() const { return loggingOut; }
    bool PlayerLoading() const { return loading; }
};
""",
        "ScriptMgr.h": """#pragma once
#include "CatalogWorldGeneration.h"
#include "Define.h"
#define COSMIC_PB59_AUTOGEAR_PROGRESSION_API 1
struct Player;
struct ScriptMgr
{
    bool known = true, retireOnRead = false;
    bool TryReadPB59AutoGearProgression(Player*, uint8& raw, uint8& effective) const
    {
        if (retireOnRead)
            InvalidateCatalogWorldSources();
        raw = effective = 1;
        return known;
    }
};
inline ScriptMgr fixtureProgression;
inline auto* sScriptMgr = &fixtureProgression;
""",
        "ActorFixture.cpp": """#include "CoreFixtureState.h"
int32 ReputationMgr::GetReputation(Faction const* faction) const
{
    auto const found = values.find(faction->id);
    return found == values.end() ? 0 : found->second;
}
uint32 ReputationMgr::GetRank(Faction const* faction) const
{
    int32 const standing = GetReputation(faction);
    return standing >= 9000 ? 6 : standing >= 3000 ? 5 : 4;
}
""",
    }
    for name, source in files.items():
        (scratch / name).write_text(source, encoding="utf-8")

    player = scratch / "Player.h"
    with player.open("a", encoding="utf-8") as fixture:
        fixture.write("""
#include "Item.h"
#include "ReputationMgr.h"
#include "WorldSession.h"
#include <array>
#include <unordered_set>

enum { EQUIPMENT_SLOT_START = 0, EQUIPMENT_SLOT_END = 19, INVENTORY_SLOT_BAG_0 = 255 };
struct Player
{
    WorldSession* session = nullptr;
    uint32 level = 60, raceMask = 2, classMask = 1;
    uint8 race = 2;
    TeamId team = TEAM_ALLIANCE;
    bool inWorld = true;
    ReputationMgr reputation;
    std::array<Item const*, EQUIPMENT_SLOT_END> equipment{};
    std::unordered_set<uint32> ownedItems, rewardedQuests, achievements;
    std::unordered_map<uint32, uint32> skills;

    auto* GetSession() const { return session; }
    bool IsInWorld() const { return inWorld; }
    uint32 GetLevel() const { return level; }
    uint8 getRace(bool) const { return race; }
    uint32 getRaceMask() const { return raceMask; }
    uint32 getClassMask() const { return classMask; }
    TeamId GetTeamId(bool) const { return team; }
    auto const& GetReputationMgr() const { return reputation; }
    auto const* GetItemByPos(uint8, uint8 slot) const { return equipment[slot]; }
    bool HasItemCount(uint32 item, uint32, bool inBankAlso) const { return !inBankAlso && ownedItems.contains(item); }
    bool GetQuestRewardStatus(uint32 quest) const { return rewardedQuests.contains(quest); }
    bool HasAchieved(uint32 id) const { return achievements.contains(id); }
    uint32 GetBaseSkillValue(uint32 skill) const
    {
        auto const found = skills.find(skill);
        return found == skills.end() ? 0 : found->second;
    }
};
""")

    dbc = scratch / "DBCStores.h"
    source = dbc.read_text(encoding="utf-8")
    source = source.replace("struct Faction { bool CanHaveReputation() const { return false; } };",
                            "struct Faction { uint32 id; bool CanHaveReputation() const { return id == 47; } };")
    source = source.replace("inline FixtureDbc<Faction> sFactionStore;", """struct FixtureFactionStore
{
    Faction standing{47}, neutral{1};
    auto const* LookupEntry(uint32 id) const { return id == 47 ? &standing : &neutral; }
};
inline FixtureFactionStore sFactionStore;""")
    dbc.write_text(source, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--core-dir", type=Path, required=True)
    parser.add_argument("--cxx", default=os.environ.get("CXX", "c++"))
    args = parser.parse_args()
    core_fixture = args.core_dir / "tests/cosmic_catalog_world/run_catalog_world_sources.py"
    materialize = runpy.run_path(str(core_fixture))["materialize_fixture"]
    with tempfile.TemporaryDirectory(prefix="pb64-autogear-native-") as directory:
        scratch = Path(directory)
        materialize(args.core_dir, scratch)
        add_actor_fixture(scratch)
        extract_command_actions(scratch)
        sources = [
            scratch / "CatalogWorldSources.cpp", scratch / "CoreFixtureState.cpp", scratch / "ActorFixture.cpp",
            BOT / "AutoGearNativeCatalog.cpp", BOT / "AutoGearNativeCommander.cpp", BOT / "AutoGearCatalogPublisher.cpp",
            TESTS / "pb64_autogear_integration.cpp",
        ]
        suffix = ".exe" if os.name == "nt" else ""
        for name, flags in (("debug", ["-O0"]), ("release", ["-O2", "-DNDEBUG"])):
            output = scratch / f"pb64-{name}{suffix}"
            subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pedantic", *flags,
                            "-I", str(scratch), "-I", str(BOT), *(str(source) for source in sources),
                            "-o", str(output)], check=True)
            subprocess.run([str(output)], check=True)
            run_command_actions(args.cxx, scratch, name, flags, suffix)


if __name__ == "__main__":
    main()
