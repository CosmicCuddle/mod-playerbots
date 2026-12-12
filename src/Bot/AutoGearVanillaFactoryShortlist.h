/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_VANILLA_FACTORY_SHORTLIST_H
#define PLAYERBOTS_AUTOGEAR_VANILLA_FACTORY_SHORTLIST_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "AutoGearVanillaEquipmentAdapter.h"

namespace PlayerbotsAutoGearSelection
{
using FactoryEquipmentRow = std::pair<std::uint32_t, std::int32_t>;  // Item entry and random property.

struct VanillaFactorySearch
{
    std::uint8_t slot;
    std::size_t shortlistTarget;
};

// Enumerate a complete native quality pass in its original order with its existing restrictions
// and current usability results. Advance owns the native window and quality fallback rules.
template <class Enumerate, class Advance>
[[nodiscard]] std::vector<FactoryEquipmentRow> CollectVanillaFactoryShortlist(
    VanillaFactorySearch search, VanillaCandidateContext const& context, PlayerbotsAutoGearSlots::Layout const& slots,
    PlayerbotsAutoGearSourceAccess::Filter const& sources, Enumerate const& enumerate, Advance const& advance)
{
    std::vector<FactoryEquipmentRow> shortlist;
    if (context.form != CommandForm::Plain || !search.shortlistTarget ||
        !PlayerbotsAutoGearExec::IsCombatSlot(search.slot) ||
        !PlayerbotsAutoGearSlots::SearchAtLevel(context.botLevel, search.slot, slots))
        return shortlist;

    auto const append =
        [&](auto const* item, std::uint32_t desiredQuality, std::int32_t randomProperty, NativeEquipmentChecks checks)
    {
        if (!item || item->Quality != desiredQuality)
            return;

        auto const candidate = AdaptVanillaEquipmentCandidate(item, search.slot, checks);
        if (candidate && AllowsVanillaCandidate(*candidate, context, slots, sources))
            shortlist.emplace_back(candidate->entry, randomProperty);
    };

    // The factory checks the shortlist size between passes and retains the whole final pass.
    do
        enumerate(append);
    while (shortlist.size() < search.shortlistTarget && advance(std::span<FactoryEquipmentRow const>(shortlist)));

    return shortlist;
}

struct RankedFactoryEquipment
{
    FactoryEquipmentRow row{};
    float score = -1.0f;
};

// Primary and secondary passes supply their own native scores and current equip checks.
template <class Score, class CanEquip>
[[nodiscard]] std::optional<RankedFactoryEquipment> RankVanillaFactoryShortlist(
    std::span<FactoryEquipmentRow const> shortlist, Score const& score, CanEquip const& canEquip)
{
    RankedFactoryEquipment best;
    bool found = false;
    for (FactoryEquipmentRow const& row : shortlist)
    {
        float const value = score(row);
        if (value > best.score && canEquip(row))
        {
            best = {row, value};
            found = true;
        }
    }
    if (!found)
        return std::nullopt;
    return best;
}
}  // namespace PlayerbotsAutoGearSelection

#endif
