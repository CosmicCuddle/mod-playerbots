/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <cstdlib>
#include <iostream>

#include "AutoGearNativeCatalog.h"

#ifdef TEST_PINNED_CORE
#include "CatalogStartupSources.h"
#include "DBCStores.h"
#include "SpellMgr.h"
#endif

using namespace PlayerbotsAutoGearCatalog;

#define CHECK(expression)                                         \
    do                                                            \
    {                                                             \
        if (!(expression))                                        \
        {                                                         \
            std::cerr << __LINE__ << ": " << #expression << '\n'; \
            std::exit(1);                                         \
        }                                                         \
    } while (false)

template <class Evidence>
bool Has(Evidence const& evidence, CatalogProblem problem)
{
    return std::ranges::find(evidence.problems, problem) != evidence.problems.end();
}

int main()
{
    CatalogPublisher publisher(MakeNativeCatalogSource());
    CHECK(publisher.Refresh().status == CatalogStatus::Disabled && !publisher.Lookup(100, 0, {}));

#ifdef TEST_PINNED_CORE
    auto missing = CaptureNativeCatalogEvidence();
    CHECK(Has(missing, CatalogProblem::StartupSourcesUnavailable) && !missing.startup);

    auto rawStartup = std::make_shared<CatalogStartupSources>();
    coreStartup = rawStartup;
    auto rawPlacement = CaptureNativeCatalogEvidence();
    CHECK(Has(rawPlacement, CatalogProblem::PlacementUnavailable));
    CHECK(Has(rawPlacement, CatalogProblem::AcquisitionUnavailable));

    fixtureObjects.placement.emplace();
    fixtureObjects.acquisition.emplace();
    auto const empty = CaptureNativeCatalogEvidence();
    CHECK(empty.startup == rawStartup && empty.placement && empty.acquisition);
    CHECK(empty.placement->creatures.empty() && empty.acquisition->quests.empty());
    CHECK(empty.problems == std::vector<CatalogProblem>{CatalogProblem::CombinedGenerationMissing});
    CHECK(publisher.Refresh(true).status == CatalogStatus::Incomplete);

    rawStartup->creatureLoot.push_back({20, 100, 0});
    rawStartup->ordinaryVendorOffers.push_back({25, 112, 40, std::array<uint32, 5>{1}});
    rawStartup->trainerBindings.push_back({25, 5, std::vector<uint32>{150}});
    fixtureObjects.placement->creatures.push_back(
        {{14, 409, 1, 1, CatalogPlacementProvenance::Mixed, {{-7}, {4}, {8}, false}}, {25, 30, 0}});
    fixtureObjects.placement->creatureLoot.push_back({14, 0, 25, 25, 16, 20});
    CatalogQuestAcquisition quest{};
    quest.questId = 4;
    quest.provenance = CatalogQuestProvenance::Mixed;
    quest.requiredMinStanding = 400;
    quest.objectives.push_back({-31, 1});
    quest.rewardSpell = 332;
    quest.reputation.push_back({4, -15.0f});
    fixtureObjects.acquisition->quests.push_back(quest);
    fixtureObjects.acquisition->killReputation.push_back({25, true, {{{4, 5, 10.0f, true}, {5, 6, 1.0f, false}}}});

    auto const copied = CaptureNativeCatalogEvidence();
    CHECK(copied.startup == rawStartup && copied.placement && copied.acquisition);
    CHECK(copied.startup->ordinaryVendorOffers[0].extendedCostId == 40);
    CHECK(copied.placement->creatures[0].placement.membership.events[0] == -7);
    CHECK(copied.placement->creatureLoot[0].lootId == 20);
    CHECK(copied.acquisition->quests[0].objectives[0].entry == -31);
    CHECK(copied.acquisition->quests[0].rewardSpell == 332);
    CHECK(copied.acquisition->quests[0].reputation[0].baseGain == -15.0f);
    CHECK(copied.acquisition->killReputation[0].teamDependent &&
          copied.acquisition->killReputation[0].awards[0].cap == 5);
    CHECK(Has(copied, CatalogProblem::LootConditionsUnproved) && Has(copied, CatalogProblem::VendorConditionsUnproved));
    CHECK(Has(copied, CatalogProblem::QuestConditionsUnproved) && Has(copied, CatalogProblem::CraftConditionsUnproved));
    CHECK(Has(copied, CatalogProblem::ReputationConditionsUnproved));

    auto const publication = publisher.Refresh(true);
    CHECK(publication.status == CatalogStatus::Incomplete && !publisher.Lookup(100, 0, {}));
    CHECK(Has(publication, CatalogProblem::CombinedGenerationMissing));
    fixtureObjects.changeGenerationDuringCopy = true;
    auto const drift = CaptureNativeCatalogEvidence();
    CHECK(Has(drift, CatalogProblem::SourceChangedDuringCapture) && !drift.startup && !drift.acquisition &&
          !drift.placement);
    fixtureObjects.acquisition->quests.clear();
    CHECK(copied.acquisition->quests.size() == 1);
#else
    auto const unavailable = publisher.Refresh(true);
    CHECK(unavailable.status == CatalogStatus::Incomplete && !publisher.Lookup(100, 0, {}));
    CHECK(Has(unavailable, CatalogProblem::CoreApiMissing));
#endif
    std::cout << "Native catalogue evidence and fail-closed publication passed\n";
}
