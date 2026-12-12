/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>

#include "AutoGearVanillaFactoryShortlist.h"

namespace
{
namespace Access = PlayerbotsAutoGearSourceAccess;
namespace Catalog = PlayerbotsAutoGearMasterSource;
namespace Equipment = PlayerbotsAutoGearExec;
namespace Selection = PlayerbotsAutoGearSelection;
namespace Slots = PlayerbotsAutoGearSlots;
using Selection::FactoryEquipmentRow;

constexpr std::uint32_t Green = 2;
constexpr std::uint32_t Epic = 4;
constexpr std::size_t NativeShortlistTarget = 25;
constexpr Slots::Layout SlotLayout{0, 1, 3, 4, 6, 7, 10, 11, 12, 13, 15, 16, 17, 18};

struct Prototype
{
    std::uint32_t ItemId;
    std::uint32_t ItemLevel;
    std::uint32_t RequiredLevel;
    std::uint32_t Quality;
};

constexpr Prototype Locked{1, 66, 1, Epic};
constexpr Prototype First{2, 64, 1, Epic};
constexpr Prototype Second{3, 65, 1, Epic};
constexpr Prototype LowerWindow{4, 58, 1, Green};
constexpr Prototype AboveCap{5, 67, 1, Epic};
constexpr Prototype AboveLevel{6, 64, 61, Epic};

unsigned checks = 0;
unsigned failures = 0;

void Check(bool condition, char const* message)
{
    ++checks;
    if (!condition)
    {
        ++failures;
        std::cerr << message << '\n';
    }
}

Catalog::SourceIndex MakeCatalog()
{
    constexpr Catalog::CreatureTemplateRow creatures[] = {{10, {}, 10}, {20, {}, 20}};
    constexpr Catalog::SpawnRow spawns[] = {{10, 309, 1}, {20, 0, 1}};
    constexpr Catalog::LootRow loot[] = {
        {10, Locked.ItemId, 0},      {20, First.ItemId, 0},    {20, Second.ItemId, 0},
        {20, LowerWindow.ItemId, 0}, {20, AboveCap.ItemId, 0}, {20, AboveLevel.ItemId, 0},
    };
    Catalog::WorldRows rows;
    rows.creatures = creatures;
    rows.creatureSpawns = spawns;
    rows.creatureLoot = loot;
    return Catalog::SourceIndex::Build(rows);
}

Selection::VanillaCandidateContext PlainContext(std::uint32_t botLevel)
{
    Selection::CapInput cap;
    cap.playerContext = true;
    cap.progressionContext = true;
    cap.policy = Selection::ApprovedCapPolicy();
    return {Selection::CommandForm::Plain, cap, botLevel, Epic};
}

void CheckFallback(Access::Filter const& sources)
{
    unsigned pass = 0;
    auto const enumerate = [&](auto const& append)
    {
        if (pass == 0)
        {
            for (std::size_t row = 0; row < NativeShortlistTarget; ++row)
                append(&Locked, Epic, 0);
            append(&LowerWindow, Epic, 0);
            append(&AboveCap, Epic, 0);
            append(&AboveLevel, Epic, 0);
        }
        else
            append(&LowerWindow, Green, -43);
    };
    auto const advance = [&](std::span<FactoryEquipmentRow const> shortlist)
    {
        if (pass++ != 0)
            return false;
        Check(shortlist.empty(), "Ineligible source, item level, required level and quality should not count");
        return shortlist.empty();
    };
    auto const shortlist = Selection::CollectVanillaFactoryShortlist(
        {SlotLayout.chest, NativeShortlistTarget}, PlainContext(60), SlotLayout, sources, enumerate, advance);
    Check(pass == 2, "The caller should reach its fallback pass after the blocked first pass");
    Check(shortlist.size() == 1 && shortlist.front() == FactoryEquipmentRow{LowerWindow.ItemId, -43},
          "The fallback should retain its exact quality and property");
}

void CheckDeferredWearability(Access::Filter const& sources)
{
    unsigned pass = 0;
    unsigned equipProbes = 0;
    auto const canEquip = [&](FactoryEquipmentRow const& row)
    {
        ++equipProbes;
        return row.first == LowerWindow.ItemId;
    };
    auto const shortlist = Selection::CollectVanillaFactoryShortlist(
        {SlotLayout.chest, NativeShortlistTarget}, PlainContext(60), SlotLayout, sources,
        [&](auto const& append)
        {
            if (pass == 0)
            {
                append(&First, Epic, -11);
                Check(equipProbes == 0, "Template admission should not probe equipment");
            }
            else
                append(&LowerWindow, Green, -13);
        },
        [&](std::span<FactoryEquipmentRow const> rows)
        {
            if (pass++ != 0)
                return false;
            Check(rows.size() == 1 && rows.front().first == First.ItemId,
                  "A row that needs a native check must reach the wearability fallback");
            return std::ranges::none_of(rows, canEquip);
        });
    Check(equipProbes == 1 && shortlist.size() == 2, "Only the fallback should have called the equip check");
    auto const winner = Selection::RankVanillaFactoryShortlist(
        shortlist, [](FactoryEquipmentRow const& row) { return row.first == First.ItemId ? 90.0f : 80.0f; }, canEquip);
    Check(winner && winner->row == FactoryEquipmentRow{LowerWindow.ItemId, -13},
          "Native ranking must skip the higher-scored row that fails its equip check");
    Check(equipProbes == 3, "Rank should recheck both candidates at their native decision point");
}

void CheckRanking(Access::Filter const& sources)
{
    unsigned advances = 0;
    auto const shortlist = Selection::CollectVanillaFactoryShortlist(
        {SlotLayout.chest, 2}, PlainContext(60), SlotLayout, sources,
        [](auto const& append)
        {
            append(&Locked, Epic, 0);
            append(&First, Epic, -21);
            append(&Second, Epic, 0);
            append(&First, Epic, 25);
        },
        [&](std::span<FactoryEquipmentRow const>)
        {
            ++advances;
            return false;
        });
    constexpr std::array<FactoryEquipmentRow, 3> expected{
        {{First.ItemId, -21}, {Second.ItemId, 0}, {First.ItemId, 25}}};
    Check(std::ranges::equal(shortlist, expected), "Keep the entire terminal pass in enumeration order");
    Check(advances == 0, "A completed shortlist should skip the fallback callback");

    auto const nativeScore = [](FactoryEquipmentRow const& row)
    {
        if (row.first == Locked.ItemId)
            return 200.0f;
        return row.second == 25 ? 80.0f : 90.0f;
    };
    unsigned primarySlotChecks = 0;
    auto const primary = Selection::RankVanillaFactoryShortlist(shortlist, nativeScore,
                                                                [&](FactoryEquipmentRow const&)
                                                                {
                                                                    ++primarySlotChecks;
                                                                    return true;
                                                                });
    Check(primary && primary->row == expected[0] && primary->score == 90.0f,
          "An ineligible high-score item should leave the first eligible tied row selected");
    Check(primarySlotChecks == 1, "A tied or lower score should not trigger a new native equip check");

    auto const secondary = Selection::RankVanillaFactoryShortlist(
        shortlist, nativeScore, [](FactoryEquipmentRow const& row) { return row.second != -21; });
    Check(secondary && secondary->row == expected[1] && secondary->score == 90.0f,
          "The secondary pass should recheck the same order with current native facts");
    auto const unavailable = Selection::RankVanillaFactoryShortlist(shortlist, nativeScore,
                                                                    [](FactoryEquipmentRow const&) { return false; });
    Check(!unavailable, "If all candidates fail native rechecks there should be no selection");
}

void CheckStarterSchedule(Access::Filter const& sources)
{
    const std::array<std::uint8_t, 6> starterSlots{
        SlotLayout.mainhand, SlotLayout.offhand, SlotLayout.feet, SlotLayout.legs, SlotLayout.chest, SlotLayout.ranged,
    };
    for (std::uint8_t slot = 0; slot < Equipment::EquipmentSlots; ++slot)
    {
        bool enumerated = false;
        auto const shortlist = Selection::CollectVanillaFactoryShortlist(
            {slot, NativeShortlistTarget}, PlainContext(4), SlotLayout, sources,
            [&](auto const& append)
            {
                enumerated = true;
                append(&First, Epic, 0);
            },
            [](std::span<FactoryEquipmentRow const>) { return false; });
        bool const scheduled = std::ranges::find(starterSlots, slot) != starterSlots.end();
        Check(enumerated == scheduled && shortlist.size() == static_cast<std::size_t>(scheduled),
              "Only the six scheduled slots should be searched at starter level");
    }
}
}  // namespace

int main()
{
    auto const index = MakeCatalog();
    Access::Filter const sources{&index, 0};
    CheckFallback(sources);
    CheckDeferredWearability(sources);
    CheckRanking(sources);
    CheckStarterSchedule(sources);
    std::cout << "checks=" << checks << " failures=" << failures << '\n';
    return failures == 0 ? 0 : 1;
}
