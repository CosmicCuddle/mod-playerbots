/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_VANILLA_EQUIPMENT_ADAPTER_H
#define PLAYERBOTS_AUTOGEAR_VANILLA_EQUIPMENT_ADAPTER_H

#include <cstdint>
#include <optional>

#include "AutoGearVanillaCandidateSelection.h"

namespace PlayerbotsAutoGearSelection
{
struct NativeEquipmentChecks
{
    bool itemAllowed = false;
    bool slotAllowed = false;
};

// Project an already-enumerated row using native results for this item and requested slot.
// The caller retains the original row, random property and score.
template <class ItemPrototype>
[[nodiscard]] constexpr std::optional<VanillaEquipmentCandidate> AdaptVanillaEquipmentCandidate(
    ItemPrototype const* item, std::uint8_t requestedSlot, NativeEquipmentChecks checks)
{
    if (!item)
        return std::nullopt;

    return VanillaEquipmentCandidate{item->ItemId,  item->ItemLevel, item->RequiredLevel,
                                     item->Quality, requestedSlot,   checks.itemAllowed && checks.slotAllowed};
}
}  // namespace PlayerbotsAutoGearSelection

#endif
