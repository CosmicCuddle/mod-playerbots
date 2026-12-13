/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutoGearNativeCatalog.h"

#include <algorithm>
#include <utility>

#if __has_include("CatalogStartupSources.h") && __has_include("CatalogPlacements.h") && \
                                                              __has_include("CatalogAcquisition.h")
#include "CatalogAcquisition.h"
#include "CatalogPlacements.h"
#include "CatalogStartupSources.h"
#include "DBCStores.h"
#include "ObjectMgr.h"
#include "SpellMgr.h"
#endif

namespace PlayerbotsAutoGearCatalog
{
NativeCatalogEvidence CaptureNativeCatalogEvidence()
{
    NativeCatalogEvidence evidence;
#if __has_include("CatalogStartupSources.h") && __has_include("CatalogPlacements.h") && \
                                                              __has_include("CatalogAcquisition.h")
    evidence.problems.push_back(CatalogProblem::CombinedGenerationMissing);
    auto const startup = GetCatalogStartupSources();
    if (!startup)
    {
        evidence.problems.push_back(CatalogProblem::StartupSourcesUnavailable);
        return evidence;
    }

    auto const dbcGeneration = GetCatalogAcquisitionDbcGeneration();
    auto const spellGeneration = sSpellMgr->GetCatalogSpellGeneration();
    auto placement = sObjectMgr->CopyCatalogPlacements();
    auto acquisition = sObjectMgr->CopyCatalogAcquisition();
    if (GetCatalogStartupSources() != startup || GetCatalogAcquisitionDbcGeneration() != dbcGeneration ||
        sSpellMgr->GetCatalogSpellGeneration() != spellGeneration)
    {
        evidence.problems.push_back(CatalogProblem::SourceChangedDuringCapture);
        return evidence;
    }

    evidence.startup = startup;
    if (placement)
        evidence.placement = std::make_shared<CatalogPlacements>(std::move(*placement));
    else
        evidence.problems.push_back(CatalogProblem::PlacementUnavailable);
    if (acquisition)
        evidence.acquisition = std::make_shared<CatalogAcquisition>(std::move(*acquisition));
    else
        evidence.problems.push_back(CatalogProblem::AcquisitionUnavailable);

    if (!startup->creatureLoot.empty() || !startup->chestLoot.empty() || !startup->containerLoot.empty() ||
        !startup->referenceLoot.empty())
    {
        evidence.problems.push_back(CatalogProblem::LootConditionsUnproved);
        evidence.problems.push_back(CatalogProblem::LootPlacementUnproved);
    }
    if (!startup->ordinaryVendorOffers.empty())
        evidence.problems.push_back(CatalogProblem::VendorConditionsUnproved);
    if (!startup->trainerBindings.empty() ||
        (evidence.acquisition &&
         (!evidence.acquisition->spells.empty() || !evidence.acquisition->skillSpells.empty() ||
          std::ranges::any_of(evidence.acquisition->items,
                              [](CatalogItemAcquisition const& item) { return !item.spells.empty(); }))))
        evidence.problems.push_back(CatalogProblem::CraftConditionsUnproved);
    if (evidence.acquisition && !evidence.acquisition->quests.empty())
        evidence.problems.push_back(CatalogProblem::QuestConditionsUnproved);
    if (evidence.acquisition &&
        (!evidence.acquisition->killReputation.empty() ||
         std::ranges::any_of(evidence.acquisition->quests,
                             [](CatalogQuestAcquisition const& quest) { return !quest.reputation.empty(); }) ||
         std::ranges::any_of(evidence.acquisition->items,
                             [](CatalogItemAcquisition const& item) { return item.requiredReputationFaction != 0; })))
        evidence.problems.push_back(CatalogProblem::ReputationConditionsUnproved);
#else
    evidence.problems.push_back(CatalogProblem::CoreApiMissing);
#endif
    return evidence;
}

CatalogSource MakeNativeCatalogSource()
{
    return {[]
            {
                CatalogFrame frame;
                frame.problems = CaptureNativeCatalogEvidence().problems;
                return frame;
            },
            [] { return Generation{}; }};
}
}  // namespace PlayerbotsAutoGearCatalog
