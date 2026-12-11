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
#include <map>
#include <utility>

#include "AutoGearCreaturePlacements.h"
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
constexpr Catalog::PrimaryCreaturePlacement PrimarySpawns[] = {
    {87939, {HiveCrawler, TempleOfAhnQiraj, NormalSpawn}},
    {88030, {Slayer, TempleOfAhnQiraj, NormalSpawn}},
    {49045, {RazzashiAdder, ZulGurub, NormalSpawn}},
    {49088, {RazzashiSerpent, ZulGurub, NormalSpawn}},
    {49102, {AxeThrower, ZulGurub, NormalSpawn}},
    {49105, {AxeThrower, ZulGurub, NormalSpawn}},
    {46787, {ScarletCavalier, EasternKingdoms, NormalSpawn}},
};

constexpr Catalog::AlternateCreaturePlacement AlternateSpawns[] = {
    {88030, Mindslayer},
    {49088, RazzashiAdder},
    {49105, AxeThrower},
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

void CheckPlacementNormalization()
{
    constexpr std::uint32_t firstSpawn = 10;
    constexpr std::uint32_t secondSpawn = 20;
    constexpr std::uint32_t orphanSpawn = 30;
    constexpr std::uint32_t cloneSpawn = 40;
    constexpr std::uint32_t primary = 100;
    constexpr std::uint32_t firstAlternate = 101;
    constexpr std::uint32_t secondAlternate = 102;
    constexpr std::uint32_t thirdAlternate = 103;
    constexpr std::uint32_t difficultyClone = 104;
    constexpr std::uint32_t missingTemplate = 105;
    constexpr std::uint8_t mixedMask = 5;

    constexpr Catalog::CreatureTemplateRow templates[] = {
        {primary, {0, difficultyClone, 0}, primary}, {firstAlternate, {}, firstAlternate},
        {secondAlternate, {}, secondAlternate},      {thirdAlternate, {}, thirdAlternate},
        {difficultyClone, {}, difficultyClone},
    };
    constexpr Catalog::PrimaryCreaturePlacement primaryRows[] = {
        {firstSpawn, {primary, TempleOfAhnQiraj, mixedMask}},
        {secondSpawn, {primary, EasternKingdoms, NormalSpawn}},
        {cloneSpawn, {difficultyClone, ZulGurub, NormalSpawn}},
    };
    constexpr Catalog::AlternateCreaturePlacement alternateRows[] = {
        {orphanSpawn, firstAlternate}, {cloneSpawn, firstAlternate},  {firstSpawn, 0},
        {firstSpawn, missingTemplate}, {firstSpawn, difficultyClone}, {firstSpawn, firstAlternate},
        {firstSpawn, firstAlternate},  {firstSpawn, secondAlternate}, {firstSpawn, thirdAlternate},
        {secondSpawn, primary},        {secondSpawn, thirdAlternate}, {secondSpawn, secondAlternate},
    };
    constexpr Catalog::SpawnRow expected[] = {
        {primary, TempleOfAhnQiraj, mixedMask},         {primary, EasternKingdoms, NormalSpawn},
        {firstAlternate, TempleOfAhnQiraj, mixedMask},  {secondAlternate, TempleOfAhnQiraj, mixedMask},
        {thirdAlternate, EasternKingdoms, NormalSpawn},
    };
    auto const placements = Catalog::NormalizeCreaturePlacements(primaryRows, alternateRows, templates);
    auto const samePlacement = [](Catalog::SpawnRow const& left, Catalog::SpawnRow const& right)
    { return left.id == right.id && left.map == right.map && left.spawnMask == right.spawnMask; };
    Check(std::ranges::equal(placements, expected, samePlacement), "Incorrect normalized placements", firstSpawn);
    Check(Catalog::NormalizeCreaturePlacements({}, alternateRows, templates).empty(), "Accepted orphan placements",
          orphanSpawn);

    constexpr Catalog::EncounterCreditRow credits[] = {{1, firstAlternate}};
    std::map<std::uint32_t, Catalog::EncounterPlace> const places{{1, {ZulGurub, 0}}};
    Check(Catalog::EncounterSpawns(credits, places, placements).empty(), "Encounter duplicated a placed alternate",
          firstAlternate);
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
    CheckPlacementNormalization();
    Catalog::WorldRows rows;
    rows.creatures = Creatures;
    rows.creatureLoot = CreatureLoot;
    rows.referenceLoot = ReferenceLoot;
    auto const primarySpawns = Catalog::NormalizeCreaturePlacements(PrimarySpawns, {}, Creatures);
    rows.creatureSpawns = primarySpawns;
    Catalog::SourceIndex const primary = Catalog::SourceIndex::Build(rows);

    auto const allSpawns = Catalog::NormalizeCreaturePlacements(PrimarySpawns, AlternateSpawns, Creatures);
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
