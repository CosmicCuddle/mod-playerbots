/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <span>
#include <vector>

#include "AutoGearSourceAccess.h"

namespace
{
namespace Catalog = PlayerbotsAutoGearMasterSource;
namespace Access = PlayerbotsAutoGearSourceAccess;

// Test-only view of the three storage paths in Core LootMgr. Chance and group selection are
// outside the existing catalog row contract. A disengaged store represents incomplete input.
struct StoredRow
{
    std::uint32_t item;
    std::int32_t reference = 0;
};

struct StoredTemplate
{
    std::uint32_t entry;
    std::span<StoredRow const> entries{};
    std::span<StoredRow const> explicitChance{};
    std::span<StoredRow const> equalChance{};
};

using Templates = std::span<StoredTemplate const>;

struct LoadedStores
{
    std::optional<Templates> creature;
    std::optional<Templates> chest;
    std::optional<Templates> container;
    std::optional<Templates> reference;
};

std::vector<Catalog::LootRow> ProjectRows(Templates templates)
{
    std::vector<Catalog::LootRow> rows;
    for (StoredTemplate const& loot : templates)
        for (auto const entries : {loot.entries, loot.explicitChance, loot.equalChance})
            for (StoredRow const& row : entries)
            {
                std::int64_t const reference = row.reference;
                rows.push_back(
                    {loot.entry, row.item, static_cast<std::uint32_t>(reference < 0 ? -reference : reference)});
            }
    return rows;
}

std::optional<Catalog::SourceIndex> Build(LoadedStores const& stores, Catalog::WorldRows rows = {})
{
    if (!stores.creature || !stores.chest || !stores.container || !stores.reference)
        return std::nullopt;

    auto const creature = ProjectRows(*stores.creature);
    auto const chest = ProjectRows(*stores.chest);
    auto const container = ProjectRows(*stores.container);
    auto const reference = ProjectRows(*stores.reference);
    rows.creatureLoot = creature;
    rows.gameobjectLoot = chest;
    rows.itemLoot = container;
    rows.referenceLoot = reference;
    return Catalog::SourceIndex::Build(rows);
}

constexpr std::uint32_t Aq = 531;
constexpr std::uint32_t Zg = 309;
constexpr std::uint8_t AqStage = 4;
constexpr std::uint8_t ZgStage = Access::Gates{}.zulGurub;

constexpr std::uint32_t AqCreature = 1;
constexpr std::uint32_t WorldCreature = 2;
constexpr std::uint32_t ZgChest = 3;
constexpr std::uint32_t SpecificReference = 301;
constexpr std::uint32_t NestedReference = 302;
constexpr std::uint32_t SharedReference = 303;
constexpr std::uint32_t OpenReference = 304;
constexpr std::uint32_t UnusedReference = 305;
constexpr std::uint32_t AqExplicitItem = 1001;
constexpr std::uint32_t AqEqualItem = 1002;
constexpr std::uint32_t ZgChestItem = 1003;
constexpr std::uint32_t AqNestedItem = 1004;
constexpr std::uint32_t SharedRaidItem = 1005;
constexpr std::uint32_t SharedWorldItem = 1006;
constexpr std::uint32_t ContainerOnlyItem = 1007;
constexpr std::uint32_t AqContainerItem = 1008;
constexpr std::uint32_t UnusedItem = 1009;

constexpr StoredRow AqEntries[] = {{SpecificReference, SpecificReference}, {OpenReference, OpenReference}};
constexpr StoredRow AqExplicit[] = {{AqExplicitItem}, {SharedReference, -static_cast<std::int32_t>(SharedReference)}};
constexpr StoredRow AqEqual[] = {{AqEqualItem}, {AqContainerItem}};
constexpr StoredRow WorldEntries[] = {{OpenReference, OpenReference}};
constexpr StoredRow ZgEntries[] = {{SharedReference, SharedReference}};
constexpr StoredRow ZgEqual[] = {{ZgChestItem}};
constexpr StoredRow ContainerContents[] = {{ContainerOnlyItem}, {AqContainerItem}};
constexpr StoredRow SpecificEntries[] = {{NestedReference, NestedReference}};
constexpr StoredRow NestedEqual[] = {{AqNestedItem}};
constexpr StoredRow SharedExplicit[] = {{SharedRaidItem}};
constexpr StoredRow OpenEntries[] = {{SharedWorldItem}};
constexpr StoredRow UnusedEntries[] = {{UnusedItem}};

// All four stores deliberately reuse entry 301. The outer store and a reference ID are
// separate namespaces, even when the numeric IDs match.
constexpr StoredTemplate CreatureLoot[] = {
    {SpecificReference, AqEntries, AqExplicit, AqEqual},
    {201, WorldEntries},
};
constexpr StoredTemplate ChestLoot[] = {{SpecificReference, ZgEntries, {}, ZgEqual}};
constexpr StoredTemplate ContainerLoot[] = {{SpecificReference, ContainerContents}};
constexpr StoredTemplate ReferenceLoot[] = {
    {SpecificReference, SpecificEntries}, {NestedReference, {}, {}, NestedEqual}, {SharedReference, {}, SharedExplicit},
    {OpenReference, OpenEntries},         {UnusedReference, UnusedEntries},
};

constexpr Catalog::CreatureTemplateRow Creatures[] = {{AqCreature, {}, SpecificReference}, {WorldCreature, {}, 201}};
constexpr Catalog::SpawnRow CreatureSpawns[] = {{AqCreature, Aq, 1}, {WorldCreature, 0, 1}};
constexpr Catalog::ChestTemplateRow Chests[] = {{ZgChest, SpecificReference}};
constexpr Catalog::SpawnRow ChestSpawns[] = {{ZgChest, Zg, 1}};

unsigned checks = 0;
unsigned failures = 0;

void Check(bool condition, char const* label, std::uint32_t item = 0)
{
    ++checks;
    if (condition)
        return;
    ++failures;
    std::cerr << label << " (item " << item << ")\n";
}

bool Allows(Catalog::SourceIndex const& index, std::uint32_t item, std::uint8_t stage)
{
    return Access::Filter{&index, stage}.Allows(item);
}

void CheckRaidItem(Catalog::SourceIndex const& index, std::uint32_t item, std::uint32_t map, std::uint8_t stage)
{
    auto const source = index.Lookup(item);
    Check(source.verdict == Catalog::Verdict::VanillaRaid && source.map == map && source.difficulty == 0,
          "Expected one normal Vanilla raid source", item);
    Check(!Allows(index, item, stage - 1), "Source should be locked before its raid opens", item);
    Check(Allows(index, item, stage), "Source should unlock when its raid opens", item);
}

void TestGameplaySources()
{
    LoadedStores const stores{Templates{CreatureLoot}, Templates{ChestLoot}, Templates{ContainerLoot},
                              Templates{ReferenceLoot}};
    auto const index =
        Build(stores,
              {.creatures = Creatures, .creatureSpawns = CreatureSpawns, .chests = Chests, .chestSpawns = ChestSpawns});
    Check(index && index->Built(), "Complete nonempty input should build an index");
    if (!index)
        return;

    CheckRaidItem(*index, AqExplicitItem, Aq, AqStage);
    CheckRaidItem(*index, AqEqualItem, Aq, AqStage);
    CheckRaidItem(*index, ZgChestItem, Zg, ZgStage);
    CheckRaidItem(*index, AqNestedItem, Aq, AqStage);

    auto const shared = index->Access(SharedRaidItem);
    Check(shared.spawned.size() == 2 && shared.spawned[0].first == Zg && shared.spawned[1].first == Aq,
          "Shared reference should have both raid placements", SharedRaidItem);
    Check(index->Lookup(SharedRaidItem).verdict == Catalog::Verdict::Unknown,
          "Two raid placements should give no exclusive raid proof", SharedRaidItem);
    Check(!Allows(*index, SharedRaidItem, ZgStage - 1) && Allows(*index, SharedRaidItem, ZgStage),
          "Shared reference should unlock at the first accessible raid", SharedRaidItem);

    auto const world = index->Access(SharedWorldItem);
    Check(world.spawned.size() == 2 && world.spawned[0].first == 0 && world.spawned[1].first == Aq,
          "Reference should retain both world and AQ placements", SharedWorldItem);
    Check(index->Lookup(SharedWorldItem).verdict == Catalog::Verdict::Unknown && Allows(*index, SharedWorldItem, 0),
          "The placed world source should make the item accessible from stage zero", SharedWorldItem);

    Check(index->Access(ContainerOnlyItem).container && index->Access(ContainerOnlyItem).spawned.empty(),
          "Container-only item should have no placement", ContainerOnlyItem);
    Check(Access::Filter{&*index, 0}.ItemReach(ContainerOnlyItem, 0) == Access::Reach::Unknown &&
              Allows(*index, ContainerOnlyItem, 0),
          "Container-only item should keep unknown reachability", ContainerOnlyItem);
    Check(
        index->Access(AqContainerItem).container && index->Lookup(AqContainerItem).verdict == Catalog::Verdict::Unknown,
        "Container source should prevent exclusive raid proof", AqContainerItem);
    Check(!Allows(*index, AqContainerItem, AqStage - 1) && Allows(*index, AqContainerItem, AqStage),
          "Container source should preserve the known raid gate", AqContainerItem);

    Check(!index->FindAccess(UnusedItem) && !Allows(*index, UnusedItem, AqStage),
          "Unreferenced template should give no source", UnusedItem);
    Check(!index->FindAccess(SpecificReference) && !index->FindAccess(SharedReference),
          "Reference link placeholder should give no item source");
}

void TestStoreCompletion()
{
    LoadedStores const complete{Templates{}, Templates{}, Templates{}, Templates{}};
    auto const empty = Build(complete);
    Check(empty && empty->Built(), "All four completed-empty stores should build an index");
    Check(empty && !Allows(*empty, AqExplicitItem, AqStage), "Completed-empty stores should give no item source");

    constexpr std::array stores{&LoadedStores::creature, &LoadedStores::chest, &LoadedStores::container,
                                &LoadedStores::reference};
    for (auto store : stores)
    {
        LoadedStores incomplete = complete;
        (incomplete.*store).reset();
        Check(!Build(incomplete), "A missing store should prevent index construction");
    }
}
}  // namespace

int main()
{
    TestGameplaySources();
    TestStoreCompletion();
    std::cout << checks - failures << '/' << checks << " loot projection checks passed\n";
    return failures ? 1 : 0;
}
