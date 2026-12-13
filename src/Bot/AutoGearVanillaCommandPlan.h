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

class Player;

namespace PlayerbotsAutoGearSelection
{
struct VerifiedVanillaCommander
{
    PlayerbotsAutoGearSourceAccess::CallerSourceFacts sourceFacts;
    std::uint8_t rawStage = 0;
    std::uint8_t effectiveStage = 0;
    std::uint32_t levelingAverage = 0;
    std::uint32_t occupiedSlotAverage = 0;
    PlayerbotsAutoGearCatalog::Generation generation;
};

// The world owner supplies a fresh, authenticated human commander and a verified RandomBot target.
// This gate checks the candidate manifest only. Inventory admission still needs exact item and custody checks.
inline CapInput VanillaCommandCap(CommandForm form, VerifiedVanillaCommander const& commander, std::uint32_t scoreLimit)
{
    CapInput input{};
    if ((form != CommandForm::Plain && form != CommandForm::Bis) || !commander.sourceFacts.level ||
        commander.sourceFacts.level > 60 || commander.rawStage >= PlayerbotsAutoGearCap::TbcEntryStage ||
        commander.effectiveStage > commander.rawStage)
        return input;

    input.playerContext = input.progressionContext = true;
    input.rawStage = commander.rawStage;
    input.effectiveStage = commander.effectiveStage;
    input.policy = ApprovedCapPolicy();
    input.scoreLimit = scoreLimit;
    bool const leveling = commander.sourceFacts.level < 60;
    bool const average = leveling || (form == CommandForm::Plain && commander.rawStage > 0);
    input.mode = average ? CapMode::Leveling : CapMode::Endgame;
    input.senderAverage = leveling ? commander.levelingAverage : commander.occupiedSlotAverage;
    input.senderSampleKnown = input.senderAverage != 0;
    return input;
}

[[nodiscard]] inline bool ValidateVanillaCommandCandidates(
    PlayerbotsAutoGearCatalog::CatalogPublisher& catalog, PlayerbotsAutoGearCatalog::Generation const& generation,
    CommandForm form, VerifiedVanillaCommander const& commander, std::uint32_t scoreLimit, std::uint32_t botLevel,
    std::uint32_t qualityLimit, PlayerbotsAutoGearSlots::Layout const& slots,
    PlayerbotsAutoGearSourceAccess::Gates gates, std::span<VanillaEquipmentCandidate const> candidates)
{
    VanillaCandidateContext const context{form, VanillaCommandCap(form, commander, scoreLimit), botLevel, qualityLimit};
    if (!generation || commander.generation != generation || catalog.CurrentGeneration() != generation ||
        candidates.empty() || candidates.size() > PlayerbotsAutoGearExec::EquipmentSlots || !context.botLevel ||
        context.botLevel > 60 || context.capInput.rawStage >= PlayerbotsAutoGearCap::TbcEntryStage)
        return false;

    std::bitset<PlayerbotsAutoGearExec::EquipmentSlots> destinations;
    for (auto const& candidate : candidates)
    {
        if (!candidate.entry || !candidate.usable || !PassesVanillaTemplateRules(candidate, context, slots) ||
            destinations[candidate.slot])
            return false;
        auto const source =
            catalog.Lookup(candidate.entry, context.capInput.effectiveStage, gates, &commander.sourceFacts);
        if (!source || !source->Eligible())
            return false;
        destinations.set(candidate.slot);
    }

    return catalog.CurrentGeneration() == generation;
}
// Run on the world owner with the live requester of this command. No Player or session pointer is retained.
[[nodiscard]] bool ValidateNativeVanillaCommandCandidates(
    Player& requester, PlayerbotsAutoGearCatalog::CatalogPublisher& catalog,
    PlayerbotsAutoGearCatalog::Generation const& generation, CommandForm form, std::uint32_t scoreLimit,
    std::uint32_t botLevel, std::uint32_t qualityLimit, PlayerbotsAutoGearSlots::Layout const& slots,
    PlayerbotsAutoGearSourceAccess::Gates gates, std::span<VanillaEquipmentCandidate const> candidates);

}  // namespace PlayerbotsAutoGearSelection

#endif
