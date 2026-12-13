/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_VANILLA_COMMAND_PLAN_H
#define PLAYERBOTS_AUTOGEAR_VANILLA_COMMAND_PLAN_H

#include <bitset>
#include <span>

#include "AutoGearCatalogPublisher.h"
#include "AutoGearVanillaCandidateSelection.h"

namespace PlayerbotsAutoGearSelection
{
struct VerifiedVanillaCommander
{
    std::uint32_t level = 0;
    std::uint8_t rawStage = 0;
    std::uint8_t effectiveStage = 0;
    std::uint32_t levelingAverage = 0;
    std::uint32_t occupiedSlotAverage = 0;
};

// The world owner supplies a fresh, authenticated human commander and a verified RandomBot target.
// This gate checks the candidate manifest only. Inventory admission still needs exact item and custody checks.
inline CapInput VanillaCommandCap(CommandForm form, VerifiedVanillaCommander const& commander, std::uint32_t scoreLimit)
{
    CapInput input{};
    if ((form != CommandForm::Plain && form != CommandForm::Bis) || !commander.level || commander.level > 60 ||
        commander.rawStage >= PlayerbotsAutoGearCap::TbcEntryStage || commander.effectiveStage > commander.rawStage)
        return input;

    input.playerContext = input.progressionContext = true;
    input.rawStage = commander.rawStage;
    input.effectiveStage = commander.effectiveStage;
    input.policy = ApprovedCapPolicy();
    input.scoreLimit = scoreLimit;
    bool const leveling = commander.level < 60;
    bool const average = leveling || (form == CommandForm::Plain && commander.rawStage > 0);
    input.mode = average ? CapMode::Leveling : CapMode::Endgame;
    input.senderAverage = leveling ? commander.levelingAverage : commander.occupiedSlotAverage;
    input.senderSampleKnown = input.senderAverage != 0;
    return input;
}

[[nodiscard]] inline bool ValidateVanillaCommandCandidates(PlayerbotsAutoGearCatalog::CatalogPublisher& catalog,
                                                           PlayerbotsAutoGearCatalog::Generation const& generation,
                                                           VanillaCandidateContext const& context,
                                                           VerifiedVanillaCommander const& commander,
                                                           PlayerbotsAutoGearSlots::Layout const& slots,
                                                           PlayerbotsAutoGearSourceAccess::Gates gates,
                                                           std::span<VanillaEquipmentCandidate const> candidates)
{
    // The current positive map and quest proofs cover a level-60 commander.
    if (commander.level != 60 || commander.rawStage != context.capInput.rawStage ||
        commander.effectiveStage != context.capInput.effectiveStage)
        return false;

    if (!generation || catalog.CurrentGeneration() != generation || candidates.empty() ||
        candidates.size() > PlayerbotsAutoGearExec::EquipmentSlots || !context.botLevel || context.botLevel > 60 ||
        context.capInput.rawStage >= PlayerbotsAutoGearCap::TbcEntryStage)
        return false;

    std::bitset<PlayerbotsAutoGearExec::EquipmentSlots> destinations;
    for (auto const& candidate : candidates)
    {
        if (!candidate.entry || !candidate.usable || !PassesVanillaTemplateRules(candidate, context, slots) ||
            destinations[candidate.slot])
            return false;
        auto const source = catalog.Lookup(candidate.entry, context.capInput.effectiveStage, gates);
        if (!source || !source->Eligible())
            return false;
        destinations.set(candidate.slot);
    }

    return catalog.CurrentGeneration() == generation;
}
}  // namespace PlayerbotsAutoGearSelection

#endif
