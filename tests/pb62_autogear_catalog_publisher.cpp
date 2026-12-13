/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <cstdlib>
#include <iostream>

#include "AutoGearCatalogPublisher.h"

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

int main()
{
    Generation generation = std::make_shared<CatalogGeneration>();
    CatalogFrame supplied;
    supplied.generation = generation;
    supplied.receipts.fill({generation, true});
    unsigned captures = 0;
    unsigned reads = 0;
    std::function<void()> afterCapture;
    std::function<void()> onCurrent;
    CatalogPublisher publisher({[&]
                                {
                                    ++captures;
                                    if (afterCapture)
                                        afterCapture();
                                    return supplied;
                                },
                                [&]
                                {
                                    ++reads;
                                    if (onCurrent)
                                        onCurrent();
                                    return generation;
                                }});
    CHECK(publisher.Refresh().status == CatalogStatus::Disabled);
    CHECK(captures == 0 && reads == 0 && !publisher.Lookup(1, 0, {}));

    CHECK(publisher.Refresh(true).status == CatalogStatus::Ready);
    auto const empty = publisher.Lookup(1, 0, {});
    CHECK(empty && empty->reach == Access::Reach::NoSource && !empty->Eligible());
    CHECK(!publisher.Lookup(1, Access::StageCount, {}));

    unsigned const quests = static_cast<unsigned>(CatalogCategory::Quests);
    supplied.receipts[quests] = {};
    CHECK(publisher.Refresh(true).status == CatalogStatus::Incomplete && !publisher.Lookup(1, 0, {}));
    supplied.receipts[quests] = {std::make_shared<CatalogGeneration>(), true};
    CHECK(publisher.Refresh(true).status == CatalogStatus::Incomplete);
    supplied.receipts[quests] = {generation, true};
    supplied.rows.creatureLoot.push_back({1, 0, 10});
    CHECK(publisher.Refresh(true).status == CatalogStatus::Incomplete);

    auto& rows = supplied.rows;
    rows.referenceLoot = {{10, 100, 0}};
    rows.creatures = {{1, {}, 1}, {2, {}, 2}, {3, {}, 3}, {4, {}, 0}};
    rows.creatureLoot.insert(rows.creatureLoot.end(), {{2, 200, 0}, {3, 300, 0}, {20, 500, 0}});
    rows.creatureSpawns = {{1, 0, 1}, {2, 309, 1}, {3, 631, 1}, {4, 0, 1}};
    rows.creatures.insert(rows.creatures.end(), {{5, {}, 5}, {6, {}, 6}});
    rows.creatureLoot.insert(rows.creatureLoot.end(), {{5, 350, 0}, {6, 351, 0}});
    rows.creatureSpawns.insert(rows.creatureSpawns.end(), {{5, 249, 4}, {6, 530, 1}});
    constexpr Access::CatalogStageMask allStages = (Access::CatalogStageMask{1} << Access::StageCount) - 1;
    rows.proof.locations = {{{0, 0}, {allStages}}, {{309, 0}, {allStages}}, {{631, 0}, {allStages}}};
    rows.proof.vendorLocations = {{4, {{0, 0}}}, {6, {{530, 0}}}};
    rows.vendorItems = {400, 413};
    rows.vendorOffers = {{4, 401, {100}}, {4, 402, {200}}, {4, 403, {999}}, {4, 404, {404}},
                         {4, 300, {}},    {4, 411, {}},    {4, 412, {411}}};
    for (auto const& offer : rows.vendorOffers)
        rows.proof.vendors.emplace(Access::VendorProofKey{offer.vendor, offer.item, offer.costItems}, allStages);
    rows.vendorOffers.push_back({4, 414, {}});  // Missing proof of non-item costs.
    rows.vendorOffers.push_back({6, 415, {}});
    rows.proof.vendors.emplace(Access::VendorProofKey{6, 415, {}}, allStages);
    rows.proof.itemsWithUnknownRequirements.insert(411);
    rows.questRewardItems = {450};
    rows.quests = {{7, {701}, {100}, {-64}}, {8, {702}, {100}, {-65}}, {9, {703}, {}, {}},
                   {10, {704}, {}, {}},      {11, {705}, {999}, {}},   {12, {706}, {}, {999}},
                   {13, {707}, {}, {}},      {14, {708}, {}, {}},      {15, {709}, {}, {}}};
    rows.questChains = {{10, -7, 0, false}, {13, 7, 0, false}, {14, 0, 27, false}, {15, 0, 0, true}};
    Access::QuestSourceLocations const ordinary{{{0, 0}}, {{0, 0}}, allStages};
    for (std::uint32_t id : {7, 8, 10, 11, 12, 13, 14, 15})
        rows.proof.quests.emplace(id, ordinary);
    rows.quests.push_back({16, {710}, {}, {}});
    rows.proof.quests.emplace(16, Access::QuestSourceLocations{{{0, 0}}, {{0, 0}}, 0});
    rows.proof.gameObjects[64] = {{309, 0}};
    rows.proof.gameObjects[65] = {{0, 0}};
    rows.crafts = {{30, 801}, {31, 802}, {32, 803}, {33, 804}};
    rows.spellSources = {{30, Master::SpellSource::Taught, 0},
                         {31, Master::SpellSource::Quest, 9},
                         {32, Master::SpellSource::Item, 100},
                         {33, Master::SpellSource::Item, 411}};
    rows.crafts.push_back({34, 805});
    rows.spellSources.push_back({34, Master::SpellSource::Taught, 0});
    rows.proof.taughtItems.emplace(801, allStages);
    rows.itemReputations = {{413, 99}};
    rows.reputationSources = {{99, false, 1}};

    CHECK(publisher.Refresh(true).status == CatalogStatus::Ready);
    supplied.rows = {};  // The published index and proof own their backing data.
    auto expect = [&](std::uint32_t item, std::uint8_t stage, Access::Reach expected)
    {
        auto const value = publisher.Lookup(item, stage, {true, true});
        CHECK(value && value->reach == expected);
        CHECK(value->Eligible() == (expected == Access::Reach::Reachable));
        return value->source.verdict;
    };
    using Access::Reach;
    expect(100, 0, Reach::Reachable);
    expect(200, 0, Reach::Locked);
    expect(350, 0, Reach::Unknown);  // The placement alone does not prove Onyxia attunement.
    expect(351, 0, Reach::Unknown);  // An unlisted map cannot prove Outland access.
    expect(401, 0, Reach::Reachable);
    expect(402, 0, Reach::Locked);
    expect(403, 0, Reach::Unknown);
    expect(404, 0, Reach::Unknown);
    expect(400, 0, Reach::Unknown);
    expect(411, 0, Reach::Unknown);
    expect(412, 0, Reach::Unknown);
    expect(413, 0, Reach::Unknown);
    expect(414, 0, Reach::Unknown);
    expect(415, 0, Reach::Unknown);
    expect(450, 0, Reach::Unknown);
    expect(500, 0, Reach::Unknown);
    expect(701, 0, Reach::Locked);
    expect(702, 0, Reach::Reachable);
    expect(703, 0, Reach::Unknown);
    expect(704, 0, Reach::Unknown);
    expect(705, 0, Reach::Unknown);
    expect(706, 0, Reach::Unknown);
    expect(707, 0, Reach::Locked);
    expect(708, 0, Reach::Unknown);
    expect(709, 0, Reach::Unknown);
    expect(710, 0, Reach::Unknown);
    expect(801, 0, Reach::Reachable);
    expect(802, 0, Reach::Unknown);
    expect(803, 0, Reach::Reachable);
    expect(804, 0, Reach::Unknown);
    expect(805, 0, Reach::Unknown);
    CHECK(expect(300, 18, Reach::Reachable) == Master::Verdict::Unknown);

    generation = std::make_shared<CatalogGeneration>();
    CHECK(!publisher.Lookup(100, 0, {}));
    Generation const newer = generation;
    generation = supplied.generation;
    CHECK(!publisher.Lookup(100, 0, {}));
    generation = newer;
    CHECK(publisher.Refresh(true).status == CatalogStatus::Stale);
    supplied.generation = generation;
    supplied.receipts.fill({generation, true});

    afterCapture = [&] { publisher.Invalidate(); };
    CHECK(publisher.Refresh(true).status == CatalogStatus::Stale);
    afterCapture = {};
    unsigned const firstCheck = reads;
    onCurrent = [&]
    {
        if (reads == firstCheck + 2)
            generation.reset();
    };
    CHECK(publisher.Refresh(true).status == CatalogStatus::Stale);
    onCurrent = {};
    generation = supplied.generation;
    CHECK(publisher.Refresh(true).status == CatalogStatus::Ready);
    unsigned const firstRead = reads;
    onCurrent = [&]
    {
        if (reads == firstRead + 2)
            publisher.Invalidate();
    };
    CHECK(!publisher.Lookup(100, 0, {}));
    CHECK(!publisher.Lookup(100, 0, {}));
    std::cout << "Playerbots catalogue publishing, conditions and generation checks passed\n";
}
