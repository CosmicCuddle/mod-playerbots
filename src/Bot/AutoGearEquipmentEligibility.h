/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_EQUIPMENT_ELIGIBILITY_H
#define PLAYERBOTS_AUTOGEAR_EQUIPMENT_ELIGIBILITY_H

#include "AutoGearProgressionCap.h"
#include <cstdint>

namespace PlayerbotsAutoGearExec
{
    constexpr std::uint8_t EquipmentSlots = 19;
    constexpr std::uint8_t SlotBody = 3;
    constexpr std::uint8_t SlotTabard = 18;

    constexpr bool IsCombatSlot(std::uint8_t slot)
    {
        return slot < EquipmentSlots && slot != SlotBody && slot != SlotTabard;
    }

    constexpr bool AllowsBisCandidate(std::uint8_t slot, std::uint32_t itemLevel, std::uint32_t quality,
                                      std::uint32_t cap, std::uint32_t qualityLimit)
    {
        return IsCombatSlot(slot) && PlayerbotsAutoGearCap::AllowsRawItemLevel(itemLevel, cap) && quality <= qualityLimit;
    }
}

#endif
