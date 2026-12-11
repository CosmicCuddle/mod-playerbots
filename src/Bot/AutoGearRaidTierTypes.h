/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_RAID_TIER_TYPES_H
#define PLAYERBOTS_AUTOGEAR_RAID_TIER_TYPES_H

#include <cstdint>

// Ported from CosmicCuddle/mod-playerbots at 1cfa0ff19b0e9aa698aee32ebcb96a619c0e6f73.
namespace PlayerbotsAutoGearSelection
{
enum class RaidPoint : std::uint8_t
{
    None,              // quest, dungeon, crafted, vendor, PvP or unknown source
    TbcT4,             // Karazhan, Gruul, Magtheridon
    TbcT5,             // Serpentshrine, Tempest Keep, Zul'Aman (141)
    TbcT6,             // Hyjal, Black Temple
    TbcSunwell,        // Sunwell Plateau
    WrathT7,           // Naxxramas, Obsidian Sanctum, Eye of Eternity
    WrathT8,           // Ulduar
    WrathT9,           // Trial of the Crusader, Onyxia 80
    WrathT10,          // Icecrown Citadel
    WrathRubySanctum,  // Ruby Sanctum: own point, below ICC at 10-man
    Ambiguous          // cross-phase sources such as Vault of Archavon
};

enum class RaidSize : std::uint8_t
{
    Unknown,
    Ten,
    TwentyFive
};
}  // namespace PlayerbotsAutoGearSelection

#endif
