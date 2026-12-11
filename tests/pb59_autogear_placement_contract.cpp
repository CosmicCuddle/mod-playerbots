/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Placement contract cases for the catalog's future loader. All rows are synthetic: entries in the
// 900000 range, real raid map ids so the bucket classification is the production one.
//   C1  encounter fallback is applied after alternate placement
//   C2  an alternate with its own heroic difficulty templates
//   C3  more than two alternates for one spawn, arriving out of Core's order

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

#include "AutoGearCreaturePlacements.h"

namespace
{
namespace Catalog = PlayerbotsAutoGearMasterSource;
using Bucket = std::pair<std::uint32_t, std::uint8_t>;

constexpr std::uint32_t RuinsOfAhnQiraj = 509;
constexpr std::uint32_t TempleOfAhnQiraj = 531;
constexpr std::uint32_t IcecrownCitadel = 631;
constexpr std::uint8_t NormalSpawn = 1;
constexpr std::uint8_t AllDifficulties = 15;

unsigned checks = 0;
unsigned failures = 0;

void Check(bool condition, char const* what, std::uint32_t id)
{
    ++checks;
    if (condition)
        return;

    ++failures;
    std::cerr << what << " id=" << id << '\n';
}

bool SamePlacement(Catalog::SpawnRow const& left, Catalog::SpawnRow const& right)
{
    return left.id == right.id && left.map == right.map && left.spawnMask == right.spawnMask;
}

bool SameSpawned(Catalog::SourceIndex const& index, std::uint32_t item, bool unattributed,
                 std::vector<Bucket> const& expected)
{
    Catalog::AccessEntry const* const facts = index.FindAccess(item);
    return facts && facts->known && facts->unattributed == unattributed && facts->spawned == expected;
}

// Core ObjectMgr reads creature_multispawn ORDER BY spawnId; within one spawn the rows come back in
// primary-key (spawnId, entry) order, and the single-spawn reload path says ORDER BY entry. This is
// the order the future loader must supply.
std::vector<Catalog::AlternateCreaturePlacement> CoreOrder(std::vector<Catalog::AlternateCreaturePlacement> rows)
{
    std::ranges::sort(
        rows, {}, [](Catalog::AlternateCreaturePlacement const& row) { return std::tuple(row.spawnId, row.entry); });
    return rows;
}

// Loader order: normalize primary and alternate placements, then add encounter fallback rows for
// credit creatures that still have no placement.
std::vector<Catalog::SpawnRow> WithEncounters(std::vector<Catalog::SpawnRow> placements,
                                              std::span<Catalog::EncounterCreditRow const> credits,
                                              std::map<std::uint32_t, Catalog::EncounterPlace> const& places)
{
    std::vector<Catalog::SpawnRow> const fallback = Catalog::EncounterSpawns(credits, places, placements);
    placements.insert(placements.end(), fallback.begin(), fallback.end());
    return placements;
}

Catalog::SourceIndex BuildIndex(std::span<Catalog::CreatureTemplateRow const> creatures,
                                std::span<Catalog::LootRow const> loot, std::span<Catalog::SpawnRow const> spawns)
{
    Catalog::WorldRows rows;
    rows.creatures = creatures;
    rows.creatureLoot = loot;
    rows.creatureSpawns = spawns;
    return Catalog::SourceIndex::Build(rows);
}

// C1. A boss that is placed only as an alternate must not also get its encounter's fallback row;
// a boss whose alternate is refused (overflow, orphan spawn) must still get one.
void CheckEncounterAfterAlternates()
{
    constexpr std::uint32_t trashSpawn = 1;
    constexpr std::uint32_t fullSpawn = 2;
    constexpr std::uint32_t orphanSpawn = 3;
    constexpr std::uint32_t trash = 900001;
    constexpr std::uint32_t placedBoss = 900002;
    constexpr std::uint32_t overflowBoss = 900009;  // sorts after both fillers
    constexpr std::uint32_t orphanBoss = 900004;
    constexpr std::uint32_t summonedBoss = 900005;
    constexpr std::uint32_t fillerLow = 900006;
    constexpr std::uint32_t fillerHigh = 900007;
    constexpr std::uint32_t placedItem = 910002;
    constexpr std::uint32_t overflowItem = 910009;
    constexpr std::uint32_t orphanItem = 910004;
    constexpr std::uint32_t summonedItem = 910005;

    constexpr Catalog::CreatureTemplateRow creatures[] = {
        {trash, {}, 0},
        {placedBoss, {}, placedBoss},
        {overflowBoss, {}, overflowBoss},
        {orphanBoss, {}, orphanBoss},
        {summonedBoss, {}, summonedBoss},
        {fillerLow, {}, 0},
        {fillerHigh, {}, 0},
    };
    constexpr Catalog::LootRow loot[] = {
        {placedBoss, placedItem, 0},
        {overflowBoss, overflowItem, 0},
        {orphanBoss, orphanItem, 0},
        {summonedBoss, summonedItem, 0},
    };
    constexpr Catalog::PrimaryCreaturePlacement primary[] = {
        {trashSpawn, {trash, TempleOfAhnQiraj, NormalSpawn}},
        {fullSpawn, {trash, TempleOfAhnQiraj, NormalSpawn}},
    };
    std::vector<Catalog::AlternateCreaturePlacement> const alternate = CoreOrder({
        {trashSpawn, placedBoss},
        {fullSpawn, fillerLow},
        {fullSpawn, fillerHigh},
        {fullSpawn, overflowBoss},  // third distinct alternate: refused by the two-slot limit
        {orphanSpawn, orphanBoss},  // no primary row: refused
    });
    // Encounters are fought on another map than the trash, so a duplicate fallback row is visible
    // as a second bucket.
    constexpr Catalog::EncounterCreditRow credits[] = {
        {1, placedBoss},
        {2, overflowBoss},
        {3, orphanBoss},
        {4, summonedBoss},
    };
    std::map<std::uint32_t, Catalog::EncounterPlace> const places{
        {1, {RuinsOfAhnQiraj, 0}},
        {2, {RuinsOfAhnQiraj, 0}},
        {3, {RuinsOfAhnQiraj, 0}},
        {4, {RuinsOfAhnQiraj, 0}},
    };

    auto const normalized = Catalog::NormalizeCreaturePlacements(primary, alternate, creatures);
    auto const spawns = WithEncounters(normalized, credits, places);
    constexpr Catalog::SpawnRow expected[] = {
        {trash, TempleOfAhnQiraj, NormalSpawn},      {trash, TempleOfAhnQiraj, NormalSpawn},
        {placedBoss, TempleOfAhnQiraj, NormalSpawn}, {fillerLow, TempleOfAhnQiraj, NormalSpawn},
        {fillerHigh, TempleOfAhnQiraj, NormalSpawn}, {overflowBoss, RuinsOfAhnQiraj, NormalSpawn},
        {orphanBoss, RuinsOfAhnQiraj, NormalSpawn},  {summonedBoss, RuinsOfAhnQiraj, NormalSpawn},
    };
    Check(std::ranges::equal(spawns, expected, SamePlacement), "C1: unexpected placements with encounters", placedBoss);

    Catalog::SourceIndex const index = BuildIndex(creatures, loot, spawns);
    Check(SameSpawned(index, placedItem, false, {{TempleOfAhnQiraj, 0}}),
          "C1: alternate-placed boss also got an encounter row", placedItem);
    Check(index.Lookup(placedItem).verdict == Catalog::Verdict::VanillaRaid &&
              index.Lookup(placedItem).map == TempleOfAhnQiraj,
          "C1: alternate-placed boss loot lost its raid provenance", placedItem);
    for (std::uint32_t item : {overflowItem, orphanItem, summonedItem})
    {
        Check(SameSpawned(index, item, false, {{RuinsOfAhnQiraj, 0}}), "C1: refused alternate lost encounter fallback",
              item);
        Check(index.Lookup(item).verdict == Catalog::Verdict::VanillaRaid && index.Lookup(item).map == RuinsOfAhnQiraj,
              "C1: encounter fallback loot lost its raid provenance", item);
    }

    // The other order (encounters from primary rows only, then alternates) gives the placed boss two
    // buckets, so its loot falls back to Unknown. This is the loader mistake C1 guards against.
    std::vector<Catalog::SpawnRow> primaryOnly;
    for (Catalog::PrimaryCreaturePlacement const& row : primary)
        primaryOnly.push_back(row.placement);
    std::vector<Catalog::SpawnRow> wrong = Catalog::EncounterSpawns(credits, places, primaryOnly);
    wrong.insert(wrong.end(), normalized.begin(), normalized.end());
    Catalog::SourceIndex const wrongIndex = BuildIndex(creatures, loot, wrong);
    Check(SameSpawned(wrongIndex, placedItem, false, {{RuinsOfAhnQiraj, 0}, {TempleOfAhnQiraj, 0}}) &&
              wrongIndex.Lookup(placedItem).verdict == Catalog::Verdict::Unknown,
          "C1: wrong-order control did not show the duplicate", placedItem);
}

// C2. The alternate inherits the parent's spawn mask, and each difficulty selects the alternate's
// own difficulty template and loot, not the primary's.
void CheckAlternateHeroicTemplates()
{
    constexpr std::uint32_t spawn = 1;
    constexpr std::uint32_t primary = 900101;
    constexpr std::uint32_t primary25 = 900102;
    constexpr std::uint32_t primary10H = 900103;
    constexpr std::uint32_t primary25H = 900104;
    constexpr std::uint32_t alternate = 900111;
    constexpr std::uint32_t alternate25 = 900112;
    constexpr std::uint32_t alternate10H = 900113;
    constexpr std::uint32_t alternate25H = 900114;
    constexpr std::uint32_t plain = 900121;  // alternate without difficulty templates
    constexpr std::uint32_t primaryHeroicItem = 910103;
    constexpr std::uint32_t alternateItems[] = {910111, 910112, 910113, 910114};
    constexpr std::uint32_t plainItem = 910121;

    constexpr Catalog::CreatureTemplateRow creatures[] = {
        {primary, {primary25, primary10H, primary25H}, primary},
        {primary25, {}, primary25},
        {primary10H, {}, primary10H},
        {primary25H, {}, primary25H},
        {alternate, {alternate25, alternate10H, alternate25H}, alternate},
        {alternate25, {}, alternate25},
        {alternate10H, {}, alternate10H},
        {alternate25H, {}, alternate25H},
        {plain, {}, plain},
    };
    constexpr Catalog::LootRow loot[] = {
        {primary10H, primaryHeroicItem, 0},   {alternate, alternateItems[0], 0},    {alternate25, alternateItems[1], 0},
        {alternate10H, alternateItems[2], 0}, {alternate25H, alternateItems[3], 0}, {plain, plainItem, 0},
    };
    constexpr Catalog::PrimaryCreaturePlacement primaryRows[] = {
        {spawn, {primary, IcecrownCitadel, AllDifficulties}},
    };
    std::vector<Catalog::AlternateCreaturePlacement> const alternateRows = CoreOrder({
        {spawn, alternate10H},  // a difficulty template is never an alternate: no slot used
        {spawn, alternate},
        {spawn, plain},
    });

    auto const spawns = Catalog::NormalizeCreaturePlacements(primaryRows, alternateRows, creatures);
    constexpr Catalog::SpawnRow expected[] = {
        {primary, IcecrownCitadel, AllDifficulties},
        {alternate, IcecrownCitadel, AllDifficulties},
        {plain, IcecrownCitadel, AllDifficulties},
    };
    Check(std::ranges::equal(spawns, expected, SamePlacement), "C2: alternate did not inherit the parent mask",
          alternate);

    Catalog::SourceIndex const index = BuildIndex(creatures, loot, spawns);
    constexpr Catalog::RaidSize sizes[] = {Catalog::RaidSize::Ten, Catalog::RaidSize::TwentyFive,
                                           Catalog::RaidSize::Ten, Catalog::RaidSize::TwentyFive};
    for (std::uint8_t diff = 0; diff < 4; ++diff)
    {
        std::uint32_t const item = alternateItems[diff];
        Catalog::SourceEntry const entry = index.Lookup(item);
        Check(SameSpawned(index, item, false, {{IcecrownCitadel, diff}}),
              "C2: alternate difficulty loot placed at the wrong difficulty", item);
        Check(entry.verdict == Catalog::Verdict::Raid && entry.point == Catalog::RaidPoint::WrathT10 &&
                  entry.map == IcecrownCitadel && entry.difficulty == diff && entry.size == sizes[diff] &&
                  entry.heroic == (diff >= 2),
              "C2: alternate difficulty loot has the wrong raid bucket", item);
    }
    Check(SameSpawned(index, primaryHeroicItem, false, {{IcecrownCitadel, 2}}),
          "C2: primary heroic loot moved to the alternate", primaryHeroicItem);

    // Without its own heroic templates the alternate's normal loot also drops in heroic modes; that
    // fallback is not heroic proof, so the item stays Unknown with an unattributed source.
    Check(SameSpawned(index, plainItem, true, {{IcecrownCitadel, 0}, {IcecrownCitadel, 1}}) &&
              index.Lookup(plainItem).verdict == Catalog::Verdict::Unknown,
          "C2: heroic fallback of a plain alternate was attributed", plainItem);
}

// C3. Which two alternates win depends on the order rows arrive in. In Core's order the two lowest
// entries win, whatever order the loader read them in; in any other order the result can differ.
void CheckOverflowOrdering()
{
    constexpr std::uint32_t spawnA = 1;
    constexpr std::uint32_t spawnB = 2;
    constexpr std::uint32_t primaryA = 900200;  // spawn A's primary is also one of its alternate rows
    constexpr std::uint32_t primaryB = 900210;
    constexpr std::uint32_t a1 = 900201;
    constexpr std::uint32_t a2 = 900202;
    constexpr std::uint32_t a3 = 900203;
    constexpr std::uint32_t b1 = 900211;
    constexpr std::uint32_t b2 = 900212;
    constexpr std::uint32_t b3 = 900213;

    constexpr Catalog::CreatureTemplateRow creatures[] = {
        {primaryA, {}, 0}, {a1, {}, 0}, {a2, {}, 0}, {a3, {}, 0},
        {primaryB, {}, 0}, {b1, {}, 0}, {b2, {}, 0}, {b3, {}, 0},
    };
    constexpr Catalog::PrimaryCreaturePlacement primary[] = {
        {spawnA, {primaryA, TempleOfAhnQiraj, NormalSpawn}},
        {spawnB, {primaryB, RuinsOfAhnQiraj, NormalSpawn}},
    };
    // Core order: spawn A keeps primaryA (a slot, no placement) and a1; spawn B keeps b1 and b2.
    constexpr Catalog::SpawnRow expected[] = {
        {primaryA, TempleOfAhnQiraj, NormalSpawn}, {primaryB, RuinsOfAhnQiraj, NormalSpawn},
        {a1, TempleOfAhnQiraj, NormalSpawn},       {b1, RuinsOfAhnQiraj, NormalSpawn},
        {b2, RuinsOfAhnQiraj, NormalSpawn},
    };

    std::vector<Catalog::AlternateCreaturePlacement> rows = {
        {spawnA, primaryA}, {spawnA, a1}, {spawnA, a2}, {spawnA, a3}, {spawnB, b1}, {spawnB, b2}, {spawnB, b3},
    };
    auto const byInput =
        [](Catalog::AlternateCreaturePlacement const& left, Catalog::AlternateCreaturePlacement const& right)
    { return std::tuple(left.spawnId, left.entry) < std::tuple(right.spawnId, right.entry); };
    std::ranges::sort(rows, byInput);

    unsigned permutations = 0;
    unsigned differing = 0;
    do
    {
        ++permutations;
        auto const sorted = Catalog::NormalizeCreaturePlacements(primary, CoreOrder(rows), creatures);
        Check(std::ranges::equal(sorted, expected, SamePlacement), "C3: Core-ordered alternates depend on read order",
              permutations);
        auto const raw = Catalog::NormalizeCreaturePlacements(primary, rows, creatures);
        Check(raw.size() >= 5 && raw.size() <= 6, "C3: unordered input broke the two-slot limit", permutations);
        if (!std::ranges::equal(raw, expected, SamePlacement))
            ++differing;
    } while (std::ranges::next_permutation(rows, byInput).found);

    Check(permutations == 5040, "C3: permutation count", permutations);
    // The same rows in descending order keep spawn A's two highest alternates and spawn B's b3 and b2,
    // so the loader cannot skip the sort.
    Check(differing > 0, "C3: no read order changed the unsorted result", differing);
    std::vector<Catalog::AlternateCreaturePlacement> descending = CoreOrder(rows);
    std::ranges::reverse(descending);
    constexpr Catalog::SpawnRow descendingResult[] = {
        {primaryA, TempleOfAhnQiraj, NormalSpawn}, {primaryB, RuinsOfAhnQiraj, NormalSpawn},
        {b3, RuinsOfAhnQiraj, NormalSpawn},        {b2, RuinsOfAhnQiraj, NormalSpawn},
        {a3, TempleOfAhnQiraj, NormalSpawn},       {a2, TempleOfAhnQiraj, NormalSpawn},
    };
    Check(std::ranges::equal(Catalog::NormalizeCreaturePlacements(primary, descending, creatures), descendingResult,
                             SamePlacement),
          "C3: descending control changed", spawnA);
}
}  // namespace

int main()
{
    CheckEncounterAfterAlternates();
    CheckAlternateHeroicTemplates();
    CheckOverflowOrdering();
    std::cout << "checks=" << checks << " failures=" << failures << '\n';
    return failures ? 1 : 0;
}
