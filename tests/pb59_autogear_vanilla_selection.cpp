/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <array>
#include <cstdint>
#include <iostream>

#include "AutoGearCommandEligibility.h"
#include "AutoGearEquipmentEligibility.h"
#include "AutoGearSlotPolicy.h"
#include "AutoGearSourceAccess.h"

namespace
{
namespace Access = PlayerbotsAutoGearSourceAccess;
namespace Catalog = PlayerbotsAutoGearMasterSource;
namespace Cap = PlayerbotsAutoGearCap;
namespace Equipment = PlayerbotsAutoGearExec;
namespace Selection = PlayerbotsAutoGearSelection;
namespace Slots = PlayerbotsAutoGearSlots;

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

struct Candidate
{
    Item entry;
    std::uint32_t itemLevel;
    std::uint32_t requiredLevel = 1;
    std::uint32_t quality = Epic;
    std::uint8_t slot = SlotLayout.chest;
    bool usable = true;
};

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

void Check(bool condition, char const* description, Context context, Item entry)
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

Selection::CapResult ResolveCap(Selection::CommandForm form, Context context)
{
    auto const phase = Selection::SenderPhaseForStage(true, context.senderLevel, context.stageKnown, context.stage);
    if (phase == Selection::SenderPhase::Unknown)
        return {};

    Selection::CapInput input;
    input.playerContext = true;
    input.progressionContext = context.stageKnown;
    input.rawStage = context.stage;
    input.effectiveStage = context.stage;
    input.mode =
        Selection::ModeForForm(form, phase == Selection::SenderPhase::Leveling, context.immediatelyAfterLeveling);
    input.policy = Selection::ApprovedCapPolicy();
    input.senderSampleKnown = context.sampleKnown;
    input.senderAverage = LevelingAverage;
    return Selection::ResolveCommandEligibility(form, input);
}

bool Accepts(Selection::CommandForm form, Candidate candidate, Context context, Access::Filter const& sources)
{
    auto const cap = ResolveCap(form, context);
    // Runtime usability is represented by supplied fixture facts.
    if (cap.preserve || !candidate.usable || candidate.requiredLevel > context.botLevel ||
        !sources.Allows(candidate.entry))
        return false;

    if (form == Selection::CommandForm::Bis)
        return Slots::AllowsBisSlot(context.botLevel, candidate.slot, SlotLayout) &&
               Equipment::AllowsBisCandidate(candidate.slot, candidate.itemLevel, candidate.quality, cap.cap, Epic);

    // The fixture supplies a fixed quality ceiling for plain candidates.
    return Equipment::IsCombatSlot(candidate.slot) &&
           Slots::SearchAtLevel(context.botLevel, candidate.slot, SlotLayout) &&
           Cap::AllowsRawItemLevel(candidate.itemLevel, cap.cap) && candidate.quality <= Epic;
}

struct Expected
{
    bool plain;
    bool bis;
};

void CheckPair(Catalog::SourceIndex const& index, auto const& blocked, Candidate candidate, Context context,
               Expected expected)
{
    Access::Filter const direct{&index, context.stage};
    Access::Filter const cached{&index, context.stage, {}, &blocked[context.stage]};
    for (Access::Filter const* filter : {&direct, &cached})
    {
        Check(Accepts(Selection::CommandForm::Plain, candidate, context, *filter) == expected.plain,
              "Plain candidate result", context, candidate.entry);
        Check(Accepts(Selection::CommandForm::Bis, candidate, context, *filter) == expected.bis, "BiS candidate result",
              context, candidate.entry);
    }
}

struct Scenario
{
    Candidate item;
    Context context;
    Expected expected;
};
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
            auto const low = ResolveCap(form, leveling);
            auto const high = ResolveCap(form, maxLevel);
            auto const first = ResolveCap(form, transition);
            Check(!low.preserve && low.cap == levelingCap, "Level 59 uses the bounded average", leveling, WorldItem);
            Check(!high.preserve && high.cap == ApprovedCaps[stage], "Level 60 uses the stage cap", maxLevel,
                  WorldItem);
            Check(!first.preserve && first.cap == (form == CommandForm::Plain ? levelingCap : ApprovedCaps[stage]),
                  "Caller-marked transition", transition, WorldItem);
        }

        CheckPair(index, blocked, {WorldItem, ApprovedCaps[stage]}, maxLevel, {true, true});
        CheckPair(index, blocked, {WorldItem, ApprovedCaps[stage] + 1}, maxLevel, {false, false});
        CheckPair(index, blocked, {WorldItem, levelingCap}, leveling, {true, true});
        CheckPair(index, blocked, {WorldItem, levelingCap + 1}, leveling, {false, false});
    }

    constexpr Scenario cases[] = {
        {{WorldItem, 64, 1, Legendary}, {0}, {false, false}},
        {{WorldItem, 64, 60}, {0, 60, 59}, {false, false}},
        {{WorldItem, 64, 60}, {0, 60, 60}, {true, true}},
        {{WorldItem, 64, 1, Epic, SlotLayout.chest, false}, {0}, {false, false}},
        {{WorldItem, 64, 1, Epic, SlotLayout.neck}, {0, 60, 29}, {false, true}},
        {{WorldItem, 64, 1, Epic, SlotLayout.neck}, {0, 60, 30}, {true, true}},
        {{WorldItem, 64, 1, Epic, Shoulders}, {0, 60, 4}, {false, false}},
        {{WorldItem, 64, 1, Epic, Shoulders}, {0, 60, 5}, {true, true}},
        {{WorldItem, 64, 1, Epic, SlotLayout.body}, {7}, {false, false}},
        {{WorldItem, 64, 1, Epic, SlotLayout.tabard}, {7}, {false, false}},
        {{WorldItem, 64}, {0, 59, 60, false, true, false}, {false, false}},
        {{WorldItem, 64}, {0, 60, 60, false, false}, {false, false}},
        {{ZgItem, 66}, {2, 59}, {false, false}},
        {{ZgItem, 66}, {3, 59}, {true, true}},
        {{AqItem, 72}, {3}, {false, false}},
        {{AqItem, 72}, {4, 59}, {false, false}},
        {{AqItem, 72}, {4, 60}, {true, true}},
        {{AqItem, 72}, {4, 60, 60, true}, {false, true}},
        {{MixedItem, 70}, {1}, {true, true}},
        {{NaxxItem, 80}, {5}, {false, false}},
        {{NaxxItem, 80}, {6}, {true, true}},
        {{UnplacedItem, 64}, {0}, {true, true}},
        {{MissingItem, 64}, {0}, {false, false}},
        // Observations using synthetic low-item-level sources in later-era maps.
        {{OutlandWorldItem, 62, 58}, {0}, {true, true}},
        {{NorthrendDungeonItem, 62, 58}, {0}, {true, true}},
        {{NorthrendDungeonItem, 62, 61}, {0}, {false, false}},
        {{KarazhanItem, 62}, {7}, {false, false}},
    };
    for (Scenario const& scenario : cases)
        CheckPair(index, blocked, scenario.item, scenario.context, scenario.expected);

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
