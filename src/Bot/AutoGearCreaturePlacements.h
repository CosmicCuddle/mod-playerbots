/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_CREATURE_PLACEMENTS_H
#define PLAYERBOTS_AUTOGEAR_CREATURE_PLACEMENTS_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <vector>

#include "AutoGearMasterSourceIndex.h"

namespace PlayerbotsAutoGearMasterSource
{
struct PrimaryCreaturePlacement
{
    std::uint32_t spawnId = 0;
    SpawnRow placement{};
};

struct AlternateCreaturePlacement
{
    std::uint32_t spawnId = 0;
    std::uint32_t entry = 0;
};

// Supply effective template rows and alternate rows in Core's acceptance order.
// Each spawn contributes its primary entry and up to two distinct alternate rows.
inline std::vector<SpawnRow> NormalizeCreaturePlacements(std::span<PrimaryCreaturePlacement const> primary,
                                                         std::span<AlternateCreaturePlacement const> alternate,
                                                         std::span<CreatureTemplateRow const> creatures)
{
    std::set<std::uint32_t> entries;
    std::set<std::uint32_t> difficultyEntries;
    for (CreatureTemplateRow const& creature : creatures)
    {
        if (creature.entry)
            entries.insert(creature.entry);
        for (std::uint32_t entry : creature.difficultyEntry)
            if (entry)
                difficultyEntries.insert(entry);
    }
    auto const canSpawn = [&](std::uint32_t entry)
    { return entries.contains(entry) && !difficultyEntries.contains(entry); };

    struct Parent
    {
        SpawnRow placement;
        std::array<std::uint32_t, 2> accepted{};
    };

    std::map<std::uint32_t, Parent> parents;
    std::vector<SpawnRow> placements;
    placements.reserve(primary.size());
    for (PrimaryCreaturePlacement const& row : primary)
        if (row.spawnId && canSpawn(row.placement.id) && parents.try_emplace(row.spawnId, Parent{row.placement}).second)
            placements.push_back(row.placement);

    for (AlternateCreaturePlacement const& row : alternate)
    {
        auto const found = parents.find(row.spawnId);
        if (found == parents.end() || !canSpawn(row.entry))
            continue;

        Parent& parent = found->second;
        if (std::ranges::find(parent.accepted, row.entry) != parent.accepted.end())
            continue;

        auto const slot = std::ranges::find(parent.accepted, 0u);
        if (slot == parent.accepted.end())
            continue;

        // An alternate equal to the primary still occupies a Core slot.
        *slot = row.entry;
        if (row.entry != parent.placement.id)
            placements.push_back({row.entry, parent.placement.map, parent.placement.spawnMask});
    }
    return placements;
}

// Ported from CosmicCuddle/mod-playerbots at 1cfa0ff19b0e9aa698aee32ebcb96a619c0e6f73.
// instance_encounters with creditType 0: the creature whose kill completes a DungeonEncounter.dbc entry.
struct EncounterCreditRow
{
    std::uint32_t encounter = 0;
    std::uint32_t creature = 0;
};

// Where an encounter happens (DungeonEncounter.dbc mapId and difficulty).
struct EncounterPlace
{
    std::uint32_t map = 0;
    std::uint32_t difficulty = 0;
};

// Raid bosses that a script summons (Nefarian, Ragnaros, Ouro, the Edge of Madness bosses) have no row in
// `creature`, so their loot cannot be placed and stays Unknown. Their encounter says where they are
// fought: one spawn row per unspawned credit creature, at the encounter's map and difficulty, in the
// same form `creature` rows have (spawnMask bit = difficulty). Creatures with real spawns are left alone.
template <class Places>
std::vector<SpawnRow> EncounterSpawns(std::span<EncounterCreditRow const> credits, Places const& places,
                                      std::span<SpawnRow const> creatureSpawns)
{
    std::vector<std::uint32_t> spawned;
    spawned.reserve(creatureSpawns.size());
    for (SpawnRow const& spawn : creatureSpawns)
        spawned.push_back(spawn.id);
    std::sort(spawned.begin(), spawned.end());
    std::vector<SpawnRow> out;
    for (EncounterCreditRow const& credit : credits)
    {
        if (!credit.creature || std::binary_search(spawned.begin(), spawned.end(), credit.creature))
            continue;
        auto const place = places.find(credit.encounter);
        if (place == places.end() || place->second.difficulty >= 8)
            continue;  // an encounter the DBC does not know, or a difficulty no spawn mask can hold
        out.push_back({credit.creature, place->second.map, static_cast<std::uint8_t>(1u << place->second.difficulty)});
    }
    return out;
}
}  // namespace PlayerbotsAutoGearMasterSource

#endif
