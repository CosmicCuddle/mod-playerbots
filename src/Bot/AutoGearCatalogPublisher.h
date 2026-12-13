/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_CATALOG_PUBLISHER_H
#define PLAYERBOTS_AUTOGEAR_CATALOG_PUBLISHER_H

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "AutoGearSourceAccess.h"

namespace PlayerbotsAutoGearCatalog
{
namespace Master = PlayerbotsAutoGearMasterSource;
namespace Access = PlayerbotsAutoGearSourceAccess;

// The producer replaces this identity before any covered source mutation.
struct CatalogGeneration
{
};
using Generation = std::shared_ptr<void const>;

enum class CatalogCategory : std::size_t
{
    Loot,
    Placement,
    Vendors,
    Quests,
    Acquisition,
    Reputation,
    Count
};

// Missing is distinct from a producer proving the category has no rows.
struct CategoryReceipt
{
    Generation generation;
    bool complete = false;
};

// Only source paths with all of their conditions represented belong in the positive rows.
// Use the legacy unstructured vendor/quest inputs only to record competing provenance.
struct CatalogRows
{
    std::vector<Master::LootRow> creatureLoot, gameobjectLoot, referenceLoot, itemLoot;
    std::vector<Master::CreatureTemplateRow> creatures;
    std::vector<Master::SpawnRow> creatureSpawns, chestSpawns;
    std::vector<Master::ChestTemplateRow> chests;
    std::vector<std::uint32_t> vendorItems, questRewardItems;
    std::vector<Master::QuestRow> quests;
    std::vector<Master::QuestChainRow> questChains;
    std::vector<Master::CraftRow> crafts;
    std::vector<Master::SpellSourceRow> spellSources;
    std::vector<Master::VendorOfferRow> vendorOffers;
    std::vector<Master::ItemReputationRow> itemReputations;
    std::vector<Master::ReputationSourceRow> reputationSources;
    std::vector<Master::ResolvedDropRow> resolvedDrops;
    std::vector<std::uint32_t> withheldLootItems;
    Access::CatalogAccessProof proof;

    Master::WorldRows View() const;
};

enum class CatalogProblem : std::uint8_t
{
    CoreApiMissing,
    CombinedGenerationMissing,
    SourceChangedDuringCapture,
    StartupSourcesUnavailable,
    PlacementUnavailable,
    AcquisitionUnavailable,
    LootConditionsUnproved,
    LootPlacementUnproved,
    VendorConditionsUnproved,
    QuestConditionsUnproved,
    CraftConditionsUnproved,
    ReputationConditionsUnproved
};

struct CatalogFrame
{
    Generation generation;
    std::array<CategoryReceipt, static_cast<std::size_t>(CatalogCategory::Count)> receipts;
    CatalogRows rows;
    std::vector<CatalogProblem> problems;
};

struct CatalogSource
{
    std::function<CatalogFrame()> capture;
    std::function<Generation()> current;
};

enum class CatalogStatus : std::uint8_t
{
    Disabled,
    Incomplete,
    Stale,
    Ready
};

struct PublicationResult
{
    CatalogStatus status;
    std::vector<CatalogProblem> problems;
};

struct ItemSourceResult
{
    Access::Reach reach;
    Master::SourceEntry source;
    bool Eligible() const { return reach == Access::Reach::Reachable; }
};

// Capture, invalidate and query on the world owner. No raw index handle can outlive a current-generation check.
class CatalogPublisher
{
public:
    explicit CatalogPublisher(CatalogSource source);
    PublicationResult Refresh(bool enabled = false);
    void Invalidate();
    [[nodiscard]] Generation CurrentGeneration();
    [[nodiscard]] std::optional<ItemSourceResult> Lookup(std::uint32_t item, std::uint8_t effectiveStage,
                                                         Access::Gates gates, Access::CallerSourceFacts const* caller = nullptr);

private:
    struct Published
    {
        Generation generation;
        Master::SourceIndex index;
        Access::CatalogAccessProof proof;
    };

    bool IsCurrent(std::shared_ptr<Published const> const& published);

    CatalogSource _source;
    std::shared_ptr<Published const> _published;
    std::uint64_t _revision = 0;
};
}  // namespace PlayerbotsAutoGearCatalog

#endif
