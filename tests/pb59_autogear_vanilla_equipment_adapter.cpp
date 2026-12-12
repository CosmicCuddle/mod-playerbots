/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>

#include "AutoGearVanillaEquipmentAdapter.h"

namespace
{
namespace Catalog = PlayerbotsAutoGearMasterSource;
namespace Selection = PlayerbotsAutoGearSelection;
namespace Slots = PlayerbotsAutoGearSlots;
namespace Access = PlayerbotsAutoGearSourceAccess;

constexpr Slots::Layout SlotLayout{0, 1, 3, 4, 6, 7, 10, 11, 12, 13, 15, 16, 17, 18};
constexpr std::uint8_t Chest = SlotLayout.chest;
constexpr std::uint32_t Epic = 4;

struct Prototype
{
    std::uint32_t ItemId;
    std::uint32_t ItemLevel;
    std::uint32_t RequiredLevel;
    std::uint32_t Quality;
};

constexpr Prototype WorldDrop{1, 64, 59, Epic};
constexpr Prototype LockedDrop{2, 66, 60, Epic};
constexpr Prototype SecondWorldDrop{3, 66, 60, Epic};
constexpr Selection::NativeEquipmentChecks NativeAllowed{true, true};

constexpr auto Projected = Selection::AdaptVanillaEquipmentCandidate(&WorldDrop, Chest, NativeAllowed);
static_assert(Projected && Projected->entry == 1 && Projected->itemLevel == 64 && Projected->requiredLevel == 59 &&
              Projected->quality == Epic && Projected->slot == Chest && Projected->usable);
static_assert(!Selection::AdaptVanillaEquipmentCandidate<Prototype>(nullptr, Chest, NativeAllowed));
static_assert(!Selection::AdaptVanillaEquipmentCandidate(&WorldDrop, Chest, {true, false})->usable);
static_assert(!Selection::AdaptVanillaEquipmentCandidate(&WorldDrop, Chest, {false, true})->usable);
static_assert(!Selection::AdaptVanillaEquipmentCandidate(&WorldDrop, Chest, {})->usable);

struct NativeRow
{
    Prototype const* item;
    Selection::NativeEquipmentChecks checks;
    float score;
    std::int32_t property;
};

Selection::VanillaCandidateContext CandidateContext(Selection::CommandForm form)
{
    Selection::CapInput cap;
    cap.playerContext = true;
    cap.progressionContext = true;
    cap.policy = Selection::ApprovedCapPolicy();
    return {form, cap, 60, Epic};
}

Catalog::SourceIndex MakeCatalog()
{
    constexpr Catalog::CreatureTemplateRow creatures[] = {{10, {}, 10}, {20, {}, 20}};
    constexpr Catalog::SpawnRow spawns[] = {{10, 0, 1}, {20, 309, 1}};
    constexpr Catalog::LootRow loot[] = {{10, 1, 0}, {20, 2, 0}, {10, 3, 0}};
    Catalog::WorldRows rows;
    rows.creatures = creatures;
    rows.creatureSpawns = spawns;
    rows.creatureLoot = loot;
    return Catalog::SourceIndex::Build(rows);
}
}  // namespace

int main()
{
    auto const catalog = MakeCatalog();
    Access::Filter const sources{&catalog, 0};
    unsigned checks = 0;
    unsigned failures = 0;
    auto const check = [&](bool condition, char const* message)
    {
        ++checks;
        if (!condition)
        {
            ++failures;
            std::cerr << message << '\n';
        }
    };

    // The native factory has already ranked these rows. Keep ties and distinct property IDs.
    constexpr std::array<NativeRow, 6> ranked{{
        {nullptr, NativeAllowed, 100.0f, 0},
        {&LockedDrop, NativeAllowed, 95.0f, 0},
        {&WorldDrop, {true, false}, 90.0f, -19},
        {&WorldDrop, NativeAllowed, 80.0f, -21},
        {&WorldDrop, NativeAllowed, 80.0f, 25},
        {&SecondWorldDrop, NativeAllowed, 75.0f, 0},
    }};

    auto const plain = CandidateContext(Selection::CommandForm::Plain);
    auto const first = std::ranges::find_if(
        ranked,
        [&](NativeRow const& row)
        {
            auto const candidate = Selection::AdaptVanillaEquipmentCandidate(row.item, Chest, row.checks);
            return candidate && Selection::AllowsVanillaCandidate(*candidate, plain, SlotLayout, sources);
        });
    check(first == ranked.begin() + 3, "Plain should select the first eligible row in native order");
    check(first != ranked.end() && first->score == 80.0f && first->property == -21,
          "Plain should retain the winning native score and property");

    auto const otherVariant = Selection::AdaptVanillaEquipmentCandidate(ranked[4].item, Chest, ranked[4].checks);
    check(otherVariant && Selection::AllowsVanillaCandidate(*otherVariant, plain, SlotLayout, sources),
          "A second property for the same item remains eligible");

    auto const bis = CandidateContext(Selection::CommandForm::Bis);
    auto const approved = Selection::AdaptVanillaEquipmentCandidate(&WorldDrop, SlotLayout.neck, NativeAllowed);
    check(approved && approved->slot == SlotLayout.neck &&
              Selection::AllowsVanillaCandidate(*approved, bis, SlotLayout, sources),
          "BiS should keep the supplied destination slot for a candidate that passes native checks");
    auto const denied = Selection::AdaptVanillaEquipmentCandidate(&WorldDrop, SlotLayout.neck, {false, true});
    check(denied && !Selection::AllowsVanillaCandidate(*denied, bis, SlotLayout, sources),
          "BiS should refuse an item if the native item check fails");
    auto const unknown = Selection::AdaptVanillaEquipmentCandidate(&WorldDrop, SlotLayout.neck, {});
    check(unknown && !Selection::AllowsVanillaCandidate(*unknown, bis, SlotLayout, sources),
          "BiS should refuse if native evidence is unavailable");

    std::cout << "checks=" << checks << " failures=" << failures << '\n';
    return failures == 0 ? 0 : 1;
}
