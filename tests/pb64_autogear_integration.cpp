/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <cstdlib>
#include <iostream>

#include "AutoGearNativeCatalog.h"
#include "AutoGearVanillaCommandPlan.h"
#include "CoreFixtureState.h"
#include "Item.h"
#include "ScriptMgr.h"
#include "WorldSession.h"

#define CHECK(expr)                                         \
    do                                                      \
    {                                                       \
        if (!(expr))                                        \
        {                                                   \
            std::cerr << __LINE__ << ": " << #expr << '\n'; \
            std::exit(1);                                   \
        }                                                   \
    } while (false)

namespace Catalog = PlayerbotsAutoGearCatalog;
namespace Selection = PlayerbotsAutoGearSelection;
using Catalog::Access::Reach;

int main()
{
    auto startup = std::make_shared<CatalogStartupSources>();
    startup->creatureLoot = {
        {21, 40, 0, 1, 0, false, false, 10}, {21, 41, 0, 1, 0, false, true, 10},   {21, 0, 51, 1, 0, true, false, 10},
        {21, 0, 52, 1, 0, false, false, 10}, {21, 42, 0, 2, 0, false, false, 10},  {21, 71, 0, 1, 0, false, false, 10},
        {21, 80, 0, 1, 0, false, false, 10}, {21, 0, 50, 1, 1, false, false, 100}, {21, 46, 0, 1, 1},
        {23, 45, 0, 1, 0, false, false, 10}};
    startup->referenceLoot = {
        {50, 43, 0, 1, 0, false, false, 10}, {51, 44, 0, 1, 0, false, false, 10}, {52, 48, 0, 1, 0, false, false, 10}};
    startup->chestLoot = {{24, 49, 0, 1, 0, false, false, 10}, {25, 50, 0, 1, 0, false, false, 10}};
    startup->containerLoot = {{80, 81, 0, 1, 0, false, false, 10}};
    startup->ordinaryVendorOffers = {{21, 61, 0, std::array<uint32, 5>{}},
                                     {21, 62, 1, std::array<uint32, 5>{40}},
                                     {22, 63, 0, std::array<uint32, 5>{}}};
    fixtureStartup = startup;

    auto& placement = fixtureObjects.placement.emplace();
    placement.creatures = {{{1, 0, 1, 1, CatalogPlacementProvenance::Ordinary, {}}, {21, 0, 0}},
                           {{2, 33, 1, 1, CatalogPlacementProvenance::Ordinary, {}}, {23, 0, 0}}};
    placement.creatureLoot = {{1, 0, 21, 21, 0x82, 21, 0, false, false, false, true},
                              {1, 0, 22, 22, 0, 0},
                              {2, 0, 23, 23, 0, 23, 0, false, false, false, true}};
    placement.gameObjects = {{{3, 0, 1, 1, CatalogPlacementProvenance::Ordinary, {}}, 31, true},
                             {{4, 0, 1, 1, CatalogPlacementProvenance::Ordinary, {}}, 32, false}};
    placement.chestLoot = {{3, 24, 0, 0}, {4, 25, 1, 0}};
    placement.containerLootItems.push_back(80);

    auto& acquisition = fixtureObjects.acquisition.emplace();
    acquisition.ordinaryTrainerSpells.emplace();
    acquisition.items.push_back({71, 0, 0, 0, 0, 0, 0, {}});
    acquisition.items.push_back({40, 0, 0, 0, 0, 0, 0, {}});
    acquisition.items.push_back({48, 0, 0, 0, 0, 47, 5, {}});
    CatalogQuestAcquisition quest{};
    quest.questId = 21;
    quest.provenance = CatalogQuestProvenance::OrdinaryStarter;
    quest.objectives.push_back({-31, 1});
    quest.requiredItems.push_back({40, 1, true});
    quest.fixedRewards.push_back({91, 1, true});
    quest.rewardSpell = 93;
    acquisition.quests.push_back(quest);
    quest.questId = 22;
    quest.prerequisiteQuests = {19};
    quest.fixedRewards.front().itemId = 95;
    quest.rewardSpell.reset();
    acquisition.quests.push_back(quest);
    quest.questId = 24;
    quest.prerequisiteQuests.clear();
    quest.fixedRewards.front().itemId = 99;
    quest.minLevel = 20;
    quest.maxLevel = 50;
    quest.raceMask = 1;
    quest.classMask = 8;
    quest.requiredSkill = 164;
    quest.requiredSkillRank = 75;
    quest.requiredMinFaction = 47;
    quest.requiredMinStanding = 3000;
    quest.requiredMaxFaction = 47;
    quest.requiredMaxStanding = 9000;
    acquisition.quests.push_back(quest);
    acquisition.questStarters = {{21, 21, 0, CatalogQuestSourceKind::Creature},
                                 {22, 21, 0, CatalogQuestSourceKind::Creature},
                                 {24, 21, 0, CatalogQuestSourceKind::Creature}};
    fixtureObjects.questEnders = {{21, 31, 0, CatalogQuestSourceKind::GameObject},
                                  {22, 31, 0, CatalogQuestSourceKind::GameObject},
                                  {24, 31, 0, CatalogQuestSourceKind::GameObject}};
    acquisition.spells = {{92, 0, CatalogSpellEffectKind::CreateItem, 98},
                          {93, 0, CatalogSpellEffectKind::CreateItem, 94},
                          {96, 0, CatalogSpellEffectKind::CreateItem, 97}};
    acquisition.skillSpells.push_back({1, 5, 96, 0, 1, 0, 0, 0, true});
    ProgressionRequirement const key{88, TEAM_ALLIANCE};
    ProgressionRequirement const reward{89, TEAM_NEUTRAL};
    ProgressionRequirement const achievement{90, TEAM_HORDE};
    fixtureObjects.access.items.push_back(&key);
    fixtureObjects.access.quests.push_back(&reward);
    fixtureObjects.access.achievements.push_back(&achievement);
    fixtureObjects.access.levelMin = 18;
    fixtureObjects.access.levelMax = 50;

    Catalog::CatalogPublisher publisher{Catalog::MakeNativeCatalogSource()};
    CHECK(publisher.Refresh().status == Catalog::CatalogStatus::Disabled);
    CHECK(publisher.Refresh(true).status == Catalog::CatalogStatus::Incomplete);
    RecordCatalogConditionLoad({.bufferedRows = 0, .finished = true});
    CaptureCatalogWorldSources();
    CHECK(publisher.Refresh(true).status == Catalog::CatalogStatus::Ready);
    for (uint32 item : {40, 43, 49, 61, 80, 81, 91})
        CHECK(publisher.Lookup(item, 0, {})->Eligible());
    for (uint32 item : {41, 42, 44, 45, 46, 50, 62, 63, 71, 94, 95, 97, 98})
        CHECK(!publisher.Lookup(item, 0, {})->Eligible());
    CHECK(publisher.Lookup(44, 0, {})->reach == Reach::Unknown);
    CHECK(!publisher.Lookup(48, 0, {})->Eligible());

    using Selection::CommandForm;
    auto makeCommander = [&](uint32 level, uint8 stage, uint32 levelingAverage, uint32 occupiedSlotAverage)
    {
        Selection::VerifiedVanillaCommander result;
        result.sourceFacts.level = level;
        result.rawStage = stage;
        result.effectiveStage = stage;
        result.levelingAverage = levelingAverage;
        result.occupiedSlotAverage = occupiedSlotAverage;
        result.generation = publisher.CurrentGeneration();
        return result;
    };
    auto commander = makeCommander(60, 1, 33, 70);
    auto cap = [&](CommandForm form, uint32 limit = 0)
    { return Selection::ResolveCommandEligibility(form, Selection::VanillaCommandCap(form, commander, limit)); };
    CHECK(cap(CommandForm::Plain).cap == 70);
    CHECK(cap(CommandForm::Bis).cap == 78);
    CHECK(cap(CommandForm::Bis, 65).cap == 65);
    commander.occupiedSlotAverage = 0;
    CHECK(cap(CommandForm::Plain).preserve);
    CHECK(cap(CommandForm::Bis).cap == 78);
    commander.rawStage = commander.effectiveStage = 0;
    CHECK(cap(CommandForm::Plain).cap == 66);
    commander.sourceFacts.level = 59;
    CHECK(cap(CommandForm::Plain).cap == 33 && cap(CommandForm::Bis).cap == 33);
    commander.levelingAverage = 0;
    CHECK(cap(CommandForm::Bis).preserve);
    commander = makeCommander(70, 8, 33, 70);
    CHECK(cap(CommandForm::Plain).preserve);
    commander = makeCommander(60, 1, 33, 70);

    PlayerbotsAutoGearSlots::Layout const slots{0, 1, 3, 4, 6, 7, 10, 11, 12, 13, 15, 16, 17, 18};
    auto form = CommandForm::Plain;
    auto const generation = publisher.CurrentGeneration();
    Selection::VanillaEquipmentCandidate const helm{40, 65, 60, 4, 0, true};
    Selection::VanillaEquipmentCandidate const duplicateSlot[]{helm, {43, 65, 60, 4, 0, true}};
    Selection::VanillaEquipmentCandidate const conditional{44, 65, 60, 4, 1, true};
    Selection::VanillaEquipmentCandidate const tooHigh{43, 74, 60, 4, 1, true};
    Selection::VanillaEquipmentCandidate cannotEquip = helm;
    cannotEquip.usable = false;
    auto check = [&](std::span<Selection::VanillaEquipmentCandidate const> candidates)
    {
        return Selection::ValidateVanillaCommandCandidates(publisher, generation, form, commander, 0, 60, 4, slots, {},
                                                           candidates);
    };
    CHECK(check(std::span{&helm, 1}));
    commander.sourceFacts.level = 59;
    CHECK(!check(std::span{&helm, 1}));
    commander.sourceFacts.level = 60;
    CHECK(!check(duplicateSlot));
    CHECK(!check(std::span{&conditional, 1}));
    CHECK(!check(std::span{&cannotEquip, 1}));
    CHECK(!check(std::span{&tooHigh, 1}));
    commander.occupiedSlotAverage = 20;
    CHECK(!check(std::span{&helm, 1}));
    form = CommandForm::Bis;
    CHECK(check(std::span{&tooHigh, 1}));

    Player player;
    WorldSession session;
    player.session = &session;
    session.player = &player;
    player.level = 30;
    Item item{40};
    player.equipment.fill(&item);
    Selection::VanillaEquipmentCandidate const gatedDrop{45, 32, 20, 4, 0, true};
    Selection::VanillaEquipmentCandidate const gatedReward{99, 32, 20, 4, 1, true};
    Selection::VanillaEquipmentCandidate const standingDrop{48, 32, 20, 4, 1, true};
    auto native = [&](Selection::VanillaEquipmentCandidate const& candidate, uint32 limit = 0)
    {
        return Selection::ValidateNativeVanillaCommandCandidates(player, publisher, generation, CommandForm::Plain,
                                                                 limit, 60, 4, slots, {}, std::span{&candidate, 1});
    };

    CHECK(!native(gatedDrop));
    player.ownedItems.insert(88);
    CHECK(!native(gatedDrop));
    player.rewardedQuests.insert(89);
    CHECK(!native(gatedDrop, 31));
    CHECK(native(gatedDrop));  // An Alliance caller is unaffected by the Horde-only achievement.
    player.level = 17;
    CHECK(!native(gatedDrop));
    player.level = 51;
    CHECK(!native(gatedDrop));
    player.level = 30;
    player.team = TEAM_HORDE;
    CHECK(!native(gatedDrop));
    player.achievements.insert(90);
    CHECK(native(gatedDrop));

    CHECK(!native(gatedReward));
    player.skills.emplace(164, 75);
    player.reputation.values.emplace(47, 2999);
    CHECK(!native(standingDrop));
    player.reputation.values[47] = 3000;
    CHECK(native(standingDrop));
    CHECK(!native(gatedReward));  // Wrong race and class.
    player.race = 1;
    player.raceMask = 1;
    CHECK(!native(gatedReward));
    player.classMask = 8;
    CHECK(native(gatedReward));
    player.skills[164] = 74;
    CHECK(!native(gatedReward));
    player.skills[164] = 75;
    player.reputation.values[47] = 9000;
    CHECK(!native(gatedReward));
    player.reputation.values[47] = 8999;
    CHECK(native(gatedReward));
    player.level = 51;
    CHECK(!native(gatedReward));
    player.level = 30;

    session.headless = true;
    CHECK(!native(gatedReward));
    session.headless = false;
    session.loggingOut = true;
    CHECK(!native(gatedReward));
    session.loggingOut = false;
    session.loading = true;
    CHECK(!native(gatedReward));
    session.loading = false;
    session.player = nullptr;
    CHECK(!native(gatedReward));
    session.player = &player;
    fixtureProgression.known = false;
    CHECK(!native(gatedReward));
    fixtureProgression.known = true;
    CHECK(native(gatedReward));
    player.race = 10;
    CHECK(!native(gatedReward));
    player.race = 1;

    fixtureProgression.retireOnRead = true;
    CHECK(!native(gatedReward));
    fixtureProgression.retireOnRead = false;

    InvalidateCatalogWorldSources();
    CHECK(!native(gatedReward));
    CHECK(!check(std::span{&helm, 1}));
    CHECK(!publisher.Lookup(40, 0, {}));
    CaptureCatalogWorldSources();
    CHECK(publisher.Refresh(true).status == Catalog::CatalogStatus::Ready);
    CHECK(!check(std::span{&helm, 1}));
    InvalidateCatalogWorldSources();
    fixtureWorld.referenceRate = 0.0f;
    fixtureConditions.vendorWide = true;
    fixtureConditions.hiddenSpawn = 3;
    CaptureCatalogWorldSources();
    CHECK(publisher.Refresh(true).status == Catalog::CatalogStatus::Ready);
    for (uint32 item : {43, 49, 61, 91})
        CHECK(!publisher.Lookup(item, 0, {})->Eligible());
    CHECK(publisher.Lookup(40, 0, {})->Eligible());

    InvalidateCatalogWorldSources();
    fixtureWorld.referenceRate = 1.0f;
    fixtureConditions.vendorWide = false;
    fixtureConditions.hiddenSpawn = 0;
    sFactionTemplateStore.row.hostile = true;
    CaptureCatalogWorldSources();
    CHECK(publisher.Refresh(true).status == Catalog::CatalogStatus::Ready);
    CHECK(!publisher.Lookup(61, 0, {})->Eligible());
    CHECK(!publisher.Lookup(91, 0, {})->Eligible());
    CHECK(publisher.Lookup(49, 0, {})->Eligible());

    InvalidateCatalogWorldSources();
    fixtureObjects.access.items.clear();
    fixtureObjects.access.quests.clear();
    fixtureObjects.access.achievements.clear();
    fixtureObjects.access.levelMin = 0;
    fixtureObjects.access.levelMax = 0;
    fixtureObjects.entrance = false;
    CaptureCatalogWorldSources();
    CHECK(publisher.Refresh(true).status == Catalog::CatalogStatus::Ready);
    CHECK(!publisher.Lookup(45, 0, {})->Eligible());

    InvalidateCatalogWorldSources();
    fixtureObjects.entrance = true;
    CaptureCatalogWorldSources();
    CHECK(publisher.Refresh(true).status == Catalog::CatalogStatus::Ready);
    CHECK(publisher.Lookup(45, 0, {})->Eligible());

    InvalidateCatalogWorldSources();
    fixtureWorld.referenceRoll = 0.0f;
    fixtureZeroLootRateItem = 40;
    CaptureCatalogWorldSources();
    CHECK(publisher.Refresh(true).status == Catalog::CatalogStatus::Ready);
    CHECK(publisher.Lookup(43, 0, {})->Eligible());
    CHECK(!publisher.Lookup(48, 0, {})->Eligible());
    CHECK(!publisher.Lookup(40, 0, {})->Eligible());

    std::cout << "Native catalogue, preserved source constraints, and Vanilla candidate admission passed\n";
}
