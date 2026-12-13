/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutoGearCatalogPublisher.h"

#include <algorithm>
#include <unordered_set>
#include <utility>

namespace PlayerbotsAutoGearCatalog
{
namespace
{
bool LootReferencesResolve(CatalogRows const& rows)
{
    std::unordered_set<std::uint32_t> references;
    for (auto const& row : rows.referenceLoot)
        references.insert(row.entry);

    for (auto const* table : {&rows.creatureLoot, &rows.gameobjectLoot, &rows.referenceLoot, &rows.itemLoot})
        if (std::ranges::any_of(
                *table, [&](Master::LootRow const& row)
                { return !row.entry || (row.reference ? !references.contains(row.reference) : !row.item); }))
            return false;
    return true;
}
}  // namespace

Master::WorldRows CatalogRows::View() const
{
    return {creatureLoot, gameobjectLoot, referenceLoot, itemLoot,         creatures,        creatureSpawns,
            chests,       chestSpawns,    vendorItems,   questRewardItems, quests,           questChains,
            crafts,       spellSources,   vendorOffers,  itemReputations,  reputationSources,
            resolvedDrops, withheldLootItems};
}

CatalogPublisher::CatalogPublisher(CatalogSource source) : _source(std::move(source)) {}

void CatalogPublisher::Invalidate()
{
    ++_revision;
    _published.reset();
}

PublicationResult CatalogPublisher::Refresh(bool enabled)
{
    Invalidate();
    if (!enabled)
        return {CatalogStatus::Disabled, {}};
    if (!_source.capture || !_source.current)
        return {CatalogStatus::Incomplete, {}};

    std::uint64_t const revision = _revision;
    CatalogFrame frame = _source.capture();
    if (revision != _revision)
        return {CatalogStatus::Stale, {}};
    if (!frame.generation || !frame.problems.empty() || !LootReferencesResolve(frame.rows) ||
        std::ranges::any_of(frame.receipts, [&](CategoryReceipt const& receipt)
                            { return !receipt.complete || receipt.generation != frame.generation; }))
        return {CatalogStatus::Incomplete, std::move(frame.problems)};

    if (_source.current() != frame.generation || revision != _revision)
        return {CatalogStatus::Stale, {}};
    auto index = Master::SourceIndex::Build(frame.rows.View());
    if (_source.current() != frame.generation || revision != _revision)
        return {CatalogStatus::Stale, {}};
    _published = std::make_shared<Published>(
        Published{std::move(frame.generation), std::move(index), std::move(frame.rows.proof)});
    return {CatalogStatus::Ready, {}};
}

bool CatalogPublisher::IsCurrent(std::shared_ptr<Published const> const& published)
{
    Generation const generation = _source.current();
    if (_published != published)
        return false;
    if (generation == published->generation)
        return true;
    Invalidate();
    return false;
}

Generation CatalogPublisher::CurrentGeneration()
{
    auto const published = _published;
    return published && IsCurrent(published) ? published->generation : Generation{};
}

std::optional<ItemSourceResult> CatalogPublisher::Lookup(std::uint32_t item, std::uint8_t effectiveStage,
                                                         Access::Gates gates, Access::CallerSourceFacts const* caller)
{
    auto const published = _published;
    if (!published || effectiveStage >= Access::StageCount || !IsCurrent(published))
        return std::nullopt;

    Access::Filter const filter{&published->index, effectiveStage, gates, nullptr, &published->proof, caller};
    Access::Reach const reach = filter.ItemReach(item, 0);
    Master::SourceEntry source{};
    if (reach == Access::Reach::Reachable)
    {
        auto const* entry = published->index.FindAccess(item);
        if (entry && !entry->vendor && !entry->questUnstructured && !entry->container && !entry->taught &&
            entry->quests.empty() && entry->fromItems.empty())
            source = published->index.Lookup(item);
    }
    if (!IsCurrent(published))
        return std::nullopt;
    return ItemSourceResult{reach, source};
}
}  // namespace PlayerbotsAutoGearCatalog
