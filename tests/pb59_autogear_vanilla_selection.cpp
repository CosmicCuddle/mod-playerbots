/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <array>
#include <cstdint>
#include <iostream>

#include "AutoGearVanillaCandidateSelection.h"

namespace
{
namespace Access = PlayerbotsAutoGearSourceAccess;
namespace Catalog = PlayerbotsAutoGearMasterSource;
namespace Selection = PlayerbotsAutoGearSelection;
namespace Slots = PlayerbotsAutoGearSlots;
using Selection::VanillaEquipmentCandidate;

constexpr Slots::Layout SlotLayout{0, 1, 3, 4, 6, 7, 10, 11, 12, 13, 15, 16, 17, 18};
constexpr std::uint8_t Shoulders = 2;
constexpr std::uint32_t Epic = 4;
constexpr std::uint32_t Legendary = 5;
constexpr std::uint32_t LevelingAverage = 70;
constexpr std::array<std::uint32_t, 8> ApprovedCaps{66, 78, 78, 83, 83, 83, 88, 92};

enum Item : std::uint32_t
{
    WorldItem = 1,
    ZgItem,
    AqItem,
    MixedItem,
    NaxxItem,
    UnplacedItem,
    MissingItem,
    OutlandWorldItem,
    NorthrendDungeonItem,
    KarazhanItem,
};

constexpr VanillaEquipmentCandidate ItemFacts(Item entry, std::uint32_t itemLevel, std::uint32_t requiredLevel = 1,
                                              std::uint32_t quality = Epic, std::uint8_t slot = SlotLayout.chest,
                                              bool usable = true)
{
    return {entry, itemLevel, requiredLevel, quality, slot, usable};
}

struct Context
{
    std::uint8_t stage;
    std::uint32_t senderLevel = 60;
    std::uint32_t botLevel = 60;
    bool immediatelyAfterLeveling = false;
    bool stageKnown = true;
    bool sampleKnown = true;
};

unsigned checks = 0;
unsigned failures = 0;

void Check(bool condition, char const* description, Context context, std::uint32_t entry)
{
    ++checks;
    if (condition)
        return;

    ++failures;
    std::cerr << description << " item=" << entry << " stage=" << unsigned(context.stage)
              << " sender=" << context.senderLevel << " bot=" << context.botLevel << '\n';
}

Catalog::SourceIndex MakeCatalog()
{
    constexpr Catalog::CreatureTemplateRow creatures[] = {
        {100, {}, 100}, {101, {}, 101}, {102, {}, 102}, {103, {}, 103},
        {104, {}, 104}, {105, {}, 105}, {106, {}, 106}, {107, {}, 107},
    };
    constexpr Catalog::SpawnRow spawns[] = {
        {100, 0, 1},    // Eastern Kingdoms
        {101, 309, 1},  // Zul'Gurub
        {102, 531, 1},  // AQ40
        {103, 533, 4},  // Individual Progression Naxxramas 40
        {105, 530, 1},  // Outland open world
        {106, 574, 1},  // Utgarde Keep
        {107, 532, 1},  // Karazhan
    };
    constexpr Catalog::LootRow loot[] = {
        {100, WorldItem, 0},    {100, MixedItem, 0},        {101, ZgItem, 0},
        {102, AqItem, 0},       {102, MixedItem, 0},        {103, NaxxItem, 0},
        {104, UnplacedItem, 0}, {105, OutlandWorldItem, 0}, {106, NorthrendDungeonItem, 0},
        {107, KarazhanItem, 0},
    };
    Catalog::WorldRows rows;
    rows.creatures = creatures;
    rows.creatureSpawns = spawns;
    rows.creatureLoot = loot;
    return Catalog::SourceIndex::Build(rows);
}

Selection::CapInput CapInputFor(Selection::CommandForm form, Context context)
{
    auto const phase = Selection::SenderPhaseForStage(true, context.senderLevel, context.stageKnown, context.stage);

    Selection::CapInput input;
    input.playerContext = true;
    input.progressionContext = phase != Selection::SenderPhase::Unknown;
    input.rawStage = context.stage;
    input.effectiveStage = context.stage;
    input.mode =
        Selection::ModeForForm(form, phase == Selection::SenderPhase::Leveling, context.immediatelyAfterLeveling);
    input.policy = Selection::ApprovedCapPolicy();
    input.senderSampleKnown = context.sampleKnown;
    input.senderAverage = LevelingAverage;
    return input;
}

struct Expected
{
    bool plain;
    bool bis;
};

void CheckPair(Catalog::SourceIndex const& index, auto const& blocked, VanillaEquipmentCandidate candidate,
               Context context, Expected expected)
{
    Access::Filter const direct{&index, context.stage};
    Access::Filter const cached{&index, context.stage, {}, &blocked[context.stage]};
    using Selection::CommandForm;
    Selection::VanillaCandidateContext const plain{CommandForm::Plain, CapInputFor(CommandForm::Plain, context),
                                                   context.botLevel, Epic};
    Selection::VanillaCandidateContext const bis{CommandForm::Bis, CapInputFor(CommandForm::Bis, context),
                                                 context.botLevel, Epic};
    for (Access::Filter const* filter : {&direct, &cached})
    {
        Check(Selection::AllowsVanillaCandidate(candidate, plain, SlotLayout, *filter) == expected.plain,
              "Plain candidate result", context, candidate.entry);
        Check(Selection::AllowsVanillaCandidate(candidate, bis, SlotLayout, *filter) == expected.bis,
              "BiS candidate result", context, candidate.entry);
    }
}

struct Scenario
{
    VanillaEquipmentCandidate item;
    Context context;
    Expected expected;
};

void CheckSelectionInputs(Catalog::SourceIndex const& index)
{
    using Selection::CommandForm;
    constexpr Context aqOpen{4};
    constexpr Context tbc{8};
    constexpr auto openWorld = ItemFacts(WorldItem, 64);
    constexpr auto aqDrop = ItemFacts(AqItem, 72);
    Access::Filter const aqSources{&index, aqOpen.stage};
    Access::Filter const laterSources{&index, 5};
    Access::Filter const earlySources{&index, 3};
    Access::Filter const tbcSources{&index, tbc.stage};
    Access::Filter const missingSources{nullptr, aqOpen.stage};

    for (CommandForm form : {CommandForm::Plain, CommandForm::Bis})
    {
        Selection::VanillaCandidateContext selection{form, CapInputFor(form, aqOpen), aqOpen.botLevel, Epic};
        Check(!Selection::AllowsVanillaCandidate(aqDrop, selection, SlotLayout, laterSources),
              "Filter stage must match the cap input", aqOpen, AqItem);
        Check(!Selection::AllowsVanillaCandidate(openWorld, selection, SlotLayout, missingSources),
              "Missing catalog refuses a candidate", aqOpen, WorldItem);
        selection.botLevel = 0;
        Check(!Selection::AllowsVanillaCandidate(ItemFacts(WorldItem, 64, 0), selection, SlotLayout, aqSources),
              "Missing target level refuses a candidate", aqOpen, WorldItem);
        selection.botLevel = aqOpen.botLevel;

        selection.capInput.effectiveStage = earlySources.effectiveStage;
        Check(Selection::AllowsVanillaCandidate(openWorld, selection, SlotLayout, earlySources),
              "Distinct valid stages retain the open-world candidate", aqOpen, WorldItem);
        Check(!Selection::AllowsVanillaCandidate(aqDrop, selection, SlotLayout, earlySources),
              "Source gate uses effective stage", aqOpen, AqItem);

        selection.capInput = CapInputFor(form, aqOpen);
        selection.capInput.scoreLimit = openWorld.itemLevel - 1;
        Check(!Selection::AllowsVanillaCandidate(openWorld, selection, SlotLayout, aqSources),
              "Configured cap still applies", aqOpen, WorldItem);
        selection.capInput.scoreLimit = 0;
        selection.qualityLimit = Epic - 1;
        Check(!Selection::AllowsVanillaCandidate(openWorld, selection, SlotLayout, aqSources),
              "Caller quality limit still applies", aqOpen, WorldItem);

        selection.qualityLimit = Epic;
        selection.capInput = CapInputFor(form, tbc);
        Check(!Selection::AllowsVanillaCandidate(openWorld, selection, SlotLayout, tbcSources),
              "Outside the Vanilla stage range", tbc, WorldItem);
    }

    Selection::VanillaCandidateContext const reset{CommandForm::Reset, CapInputFor(CommandForm::Reset, aqOpen),
                                                   aqOpen.botLevel, Epic};
    Check(!Selection::AllowsVanillaCandidate(openWorld, reset, SlotLayout, aqSources), "Only plain and BiS are handled",
          aqOpen, WorldItem);
}
}  // namespace

int main()
{
    auto const index = MakeCatalog();
    auto const blocked = Access::BlockedSets(index, {});
    using Selection::CommandForm;
    for (std::uint8_t stage = 0; stage < ApprovedCaps.size(); ++stage)
    {
        Context const leveling{stage, 59};
        Context const maxLevel{stage, 60};
        Context const transition{stage, 60, 60, true};
        std::uint32_t const levelingCap = ApprovedCaps[stage] < LevelingAverage ? ApprovedCaps[stage] : LevelingAverage;

        for (CommandForm form : {CommandForm::Plain, CommandForm::Bis})
        {
            auto const low = Selection::ResolveCommandEligibility(form, CapInputFor(form, leveling));
            auto const high = Selection::ResolveCommandEligibility(form, CapInputFor(form, maxLevel));
            auto const first = Selection::ResolveCommandEligibility(form, CapInputFor(form, transition));
            Check(!low.preserve && low.cap == levelingCap, "Level 59 uses the bounded average", leveling, WorldItem);
            Check(!high.preserve && high.cap == ApprovedCaps[stage], "Level 60 uses the stage cap", maxLevel,
                  WorldItem);
            Check(!first.preserve && first.cap == (form == CommandForm::Plain ? levelingCap : ApprovedCaps[stage]),
                  "Caller-marked transition", transition, WorldItem);
        }

        CheckPair(index, blocked, ItemFacts(WorldItem, ApprovedCaps[stage]), maxLevel, {true, true});
        CheckPair(index, blocked, ItemFacts(WorldItem, ApprovedCaps[stage] + 1), maxLevel, {false, false});
        CheckPair(index, blocked, ItemFacts(WorldItem, levelingCap), leveling, {true, true});
        CheckPair(index, blocked, ItemFacts(WorldItem, levelingCap + 1), leveling, {false, false});
    }

    constexpr Scenario cases[] = {
        {ItemFacts(WorldItem, 64, 1, Legendary), {0}, {false, false}},
        {ItemFacts(WorldItem, 64, 60), {0, 60, 59}, {false, false}},
        {ItemFacts(WorldItem, 64, 60), {0, 60, 60}, {true, true}},
        {ItemFacts(WorldItem, 64, 1, Epic, SlotLayout.chest, false), {0}, {false, false}},
        {ItemFacts(WorldItem, 64, 1, Epic, SlotLayout.neck), {0, 60, 29}, {false, true}},
        {ItemFacts(WorldItem, 64, 1, Epic, SlotLayout.neck), {0, 60, 30}, {true, true}},
        {ItemFacts(WorldItem, 64, 1, Epic, Shoulders), {0, 60, 4}, {false, false}},
        {ItemFacts(WorldItem, 64, 1, Epic, Shoulders), {0, 60, 5}, {true, true}},
        {ItemFacts(WorldItem, 64, 1, Epic, SlotLayout.body), {7}, {false, false}},
        {ItemFacts(WorldItem, 64, 1, Epic, SlotLayout.tabard), {7}, {false, false}},
        {ItemFacts(WorldItem, 64), {0, 59, 60, false, true, false}, {false, false}},
        {ItemFacts(WorldItem, 64), {0, 60, 60, false, false}, {false, false}},
        {ItemFacts(ZgItem, 66), {2, 59}, {false, false}},
        {ItemFacts(ZgItem, 66), {3, 59}, {true, true}},
        {ItemFacts(AqItem, 72), {3}, {false, false}},
        {ItemFacts(AqItem, 72), {4, 59}, {false, false}},
        {ItemFacts(AqItem, 72), {4, 60}, {true, true}},
        {ItemFacts(AqItem, 72), {4, 60, 60, true}, {false, true}},
        {ItemFacts(MixedItem, 70), {1}, {true, true}},
        {ItemFacts(NaxxItem, 80), {5}, {false, false}},
        {ItemFacts(NaxxItem, 80), {6}, {true, true}},
        {ItemFacts(UnplacedItem, 64), {0}, {true, true}},
        {ItemFacts(MissingItem, 64), {0}, {false, false}},
        // Observations using synthetic low-item-level sources in later-era maps.
        {ItemFacts(OutlandWorldItem, 62, 58), {0}, {true, true}},
        {ItemFacts(NorthrendDungeonItem, 62, 58), {0}, {true, true}},
        {ItemFacts(NorthrendDungeonItem, 62, 61), {0}, {false, false}},
        {ItemFacts(KarazhanItem, 62), {7}, {false, false}},
    };
    for (Scenario const& scenario : cases)
        CheckPair(index, blocked, scenario.item, scenario.context, scenario.expected);

    CheckSelectionInputs(index);

    Access::Filter const start{&index, 0};
    Check(index.Lookup(MixedItem).verdict == Catalog::Verdict::Unknown, "Mixed source has no raid provenance", {0},
          MixedItem);
    Check(index.Lookup(AqItem).verdict == Catalog::Verdict::VanillaRaid, "AQ40 is Vanilla raid evidence", {4}, AqItem);
    Check(index.Lookup(NaxxItem).verdict == Catalog::Verdict::VanillaRaid, "Naxxramas 40 is Vanilla raid evidence", {6},
          NaxxItem);
    Check(index.Lookup(KarazhanItem).verdict == Catalog::Verdict::Raid, "Karazhan has raid evidence", {7},
          KarazhanItem);
    Check(start.ItemReach(UnplacedItem, 0) == Access::Reach::Unknown, "Unplaced source is unknown", {0}, UnplacedItem);
    Check(start.ItemReach(MissingItem, 0) == Access::Reach::NoSource, "Missing source has no evidence", {0},
          MissingItem);

    std::cout << "checks=" << checks << " failures=" << failures << '\n';
    return failures == 0 ? 0 : 1;
}
