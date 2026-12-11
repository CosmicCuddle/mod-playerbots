/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <utility>
#include <vector>

#include "AutoGearSourceAccess.h"

namespace
{
namespace Catalog = PlayerbotsAutoGearMasterSource;
namespace Access = PlayerbotsAutoGearSourceAccess;
using Bucket = std::pair<std::uint32_t, std::uint8_t>;

constexpr std::uint32_t TempleOfAhnQiraj = 531;
constexpr std::uint32_t ZulGurub = 309;
constexpr std::uint32_t EasternKingdoms = 0;
constexpr std::uint8_t NormalSpawn = 1;
constexpr std::uint8_t AqGate = 4;
constexpr std::uint8_t DefaultZgGate = 3;
constexpr std::uint8_t LastVanillaStage = 7;
static_assert(Access::Gates{}.zulGurub == DefaultZgGate);

constexpr std::uint32_t Mindslayer = 15246;
constexpr std::uint32_t Slayer = 15250;
constexpr std::uint32_t HiveCrawler = 15240;
constexpr std::uint32_t RazzashiAdder = 11372;
constexpr std::uint32_t RazzashiSerpent = 11371;
constexpr std::uint32_t AxeThrower = 11350;
constexpr std::uint32_t ScarletCavalier = 1836;
constexpr std::uint32_t ArcaneCoverReference = 24033;
constexpr std::uint32_t ArcaneCover = 8292;
constexpr std::uint32_t ZulianCoin = 19698;
constexpr std::uint32_t IdolOfTheSun = 20874;
constexpr std::uint32_t RedeemedProphecyGloves = 21889;
constexpr std::uint32_t ShardOfTheFallenStar = 21891;

// Subset of Core e6310e8e63b96fc5db3aaedd074e76c035536ad6, data/sql/base/db_world.
// creature GUIDs 87939, 88030, 49045, 49088, 49102, 49105 and 46787.
constexpr Catalog::SpawnRow PrimarySpawns[] = {
    {HiveCrawler, TempleOfAhnQiraj, NormalSpawn},
    {Slayer, TempleOfAhnQiraj, NormalSpawn},
    {RazzashiAdder, ZulGurub, NormalSpawn},
    {RazzashiSerpent, ZulGurub, NormalSpawn},
    {AxeThrower, ZulGurub, NormalSpawn},
    {AxeThrower, ZulGurub, NormalSpawn},
    {ScarletCavalier, EasternKingdoms, NormalSpawn},
};

// Normalized fixture facts from the same parent rows (GUIDs 88030, 49088 and 49105).
constexpr Catalog::SpawnRow AlternateSpawns[] = {
    {Mindslayer, TempleOfAhnQiraj, NormalSpawn},
    {RazzashiAdder, ZulGurub, NormalSpawn},
    {AxeThrower, ZulGurub, NormalSpawn},
};

constexpr Catalog::CreatureTemplateRow Creatures[] = {
    {HiveCrawler, {}, HiveCrawler},         {Slayer, {}, Slayer},
    {Mindslayer, {}, Mindslayer},           {RazzashiAdder, {}, RazzashiAdder},
    {RazzashiSerpent, {}, RazzashiSerpent}, {AxeThrower, {}, AxeThrower},
    {ScarletCavalier, {}, ScarletCavalier},
};

constexpr Catalog::LootRow CreatureLoot[] = {
    {HiveCrawler, RedeemedProphecyGloves, 0},
    {HiveCrawler, ShardOfTheFallenStar, 0},
    {Slayer, IdolOfTheSun, 0},
    {Mindslayer, RedeemedProphecyGloves, 0},
    {Mindslayer, ShardOfTheFallenStar, 0},
    {Mindslayer, IdolOfTheSun, 0},
    {Mindslayer, ArcaneCoverReference, ArcaneCoverReference},
    {ScarletCavalier, ArcaneCoverReference, ArcaneCoverReference},
    {RazzashiAdder, ZulianCoin, 0},
    {AxeThrower, ZulianCoin, 0},
};

constexpr Catalog::LootRow ReferenceLoot[] = {{ArcaneCoverReference, ArcaneCover, 0}};

unsigned checks = 0;
unsigned failures = 0;

void Check(bool condition, char const* what, std::uint32_t item, int stage = -1)
{
    ++checks;
    if (condition)
        return;

    ++failures;
    std::cerr << what << " item=" << item << " stage=" << stage << '\n';
}

void CheckSources(Catalog::SourceIndex const& index, std::uint32_t item, bool unattributed,
                  std::initializer_list<Bucket> expected)
{
    Catalog::AccessEntry const* const facts = index.FindAccess(item);
    Check(facts && facts->known && facts->unattributed == unattributed &&
              std::equal(facts->spawned.begin(), facts->spawned.end(), expected.begin(), expected.end()),
          "Unexpected source placements", item);
}

void CheckVanillaRaid(Catalog::SourceIndex const& index, std::uint32_t item, std::uint32_t map)
{
    Catalog::SourceEntry const entry = index.Lookup(item);
    Check(entry.verdict == Catalog::Verdict::VanillaRaid && entry.map == map && entry.difficulty == 0 &&
              entry.point == Catalog::RaidPoint::None && entry.size == Catalog::RaidSize::Unknown && !entry.heroic,
          "Expected Vanilla raid provenance without raid tier evidence", item);
}

void CheckStageAccess(Catalog::SourceIndex const& index, std::uint8_t zgGate)
{
    Access::Gates gates;
    gates.zulGurub = zgGate;
    auto const blocked = Access::BlockedSets(index, gates);
    constexpr std::array aqItems{RedeemedProphecyGloves, ShardOfTheFallenStar, IdolOfTheSun};
    for (std::uint8_t stage = 0; stage <= LastVanillaStage; ++stage)
    {
        Access::Filter const direct{&index, stage, gates};
        Access::Filter const cached{&index, stage, gates, &blocked[stage]};
        for (std::uint32_t item : aqItems)
        {
            Check(direct.Allows(item) == (stage >= AqGate), "Unexpected AQ40 access", item, stage);
            Check(cached.Allows(item) == direct.Allows(item), "Cached AQ40 access differs", item, stage);
        }
        Check(direct.Allows(ArcaneCover) && cached.Allows(ArcaneCover), "Open-world source lost", ArcaneCover, stage);
        Check(direct.Allows(ZulianCoin) == (stage >= zgGate), "Unexpected ZG access", ZulianCoin, stage);
        Check(cached.Allows(ZulianCoin) == direct.Allows(ZulianCoin), "Cached ZG access differs", ZulianCoin, stage);
    }
}
}  // namespace

int main()
{
    Catalog::WorldRows rows;
    rows.creatures = Creatures;
    rows.creatureLoot = CreatureLoot;
    rows.referenceLoot = ReferenceLoot;
    rows.creatureSpawns = PrimarySpawns;
    Catalog::SourceIndex const primary = Catalog::SourceIndex::Build(rows);

    std::vector<Catalog::SpawnRow> allSpawns(std::begin(PrimarySpawns), std::end(PrimarySpawns));
    allSpawns.insert(allSpawns.end(), std::begin(AlternateSpawns), std::end(AlternateSpawns));
    rows.creatureSpawns = allSpawns;
    Catalog::SourceIndex const complete = Catalog::SourceIndex::Build(rows);

    for (std::uint32_t item : {RedeemedProphecyGloves, ShardOfTheFallenStar, IdolOfTheSun})
    {
        CheckSources(primary, item, true, {{TempleOfAhnQiraj, 0}});
        Check(primary.Lookup(item).verdict == Catalog::Verdict::Unknown, "Unplaced Mindslayer was attributed", item);
        CheckSources(complete, item, false, {{TempleOfAhnQiraj, 0}});
        CheckVanillaRaid(complete, item, TempleOfAhnQiraj);
    }

    CheckSources(primary, ArcaneCover, true, {{EasternKingdoms, 0}});
    CheckSources(complete, ArcaneCover, false, {{EasternKingdoms, 0}, {TempleOfAhnQiraj, 0}});
    Check(complete.Lookup(ArcaneCover).verdict == Catalog::Verdict::Unknown,
          "Open-world and AQ40 loot was classified as raid-only", ArcaneCover);

    CheckSources(primary, ZulianCoin, false, {{ZulGurub, 0}});
    CheckSources(complete, ZulianCoin, false, {{ZulGurub, 0}});
    CheckVanillaRaid(primary, ZulianCoin, ZulGurub);
    CheckVanillaRaid(complete, ZulianCoin, ZulGurub);

    for (std::uint8_t gate : {std::uint8_t{0}, DefaultZgGate, LastVanillaStage, std::uint8_t{8}})
    {
        CheckStageAccess(primary, gate);
        CheckStageAccess(complete, gate);
    }

    std::cout << "checks=" << checks << " failures=" << failures << '\n';
    return failures == 0 ? 0 : 1;
}
