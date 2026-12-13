/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_VANILLA_KEYWORD_CAP_H
#define PLAYERBOTS_AUTOGEAR_VANILLA_KEYWORD_CAP_H

#include "AutoGearCommandEligibility.h"

namespace PlayerbotsAutoGearSelection
{
struct VanillaKeywordCapFacts
{
    bool progressionKnown = false;
    std::uint32_t commanderLevel = 0;
    std::uint8_t rawStage = 0;
    std::uint8_t effectiveStage = 0;
    std::uint32_t levelingAverage = 0;
    std::uint32_t occupiedSlotAverage = 0;
    std::uint32_t matchAverage = 0;  // Separate sample of the bot's master, not a typed target.
};

// Read-only planning policy. No command dispatch, equip permission or inventory operation.
// Reset+match uses Match; reset+colour uses Quality. Reset intent is retained by the caller.
[[nodiscard]] constexpr CapInput BuildVanillaKeywordCapInput(CommandForm form, VanillaKeywordCapFacts const& facts,
                                                             std::uint32_t scoreLimit)
{
    CapInput input{};
    if (!KnownCommandForm(form) || form == CommandForm::Numeric || form == CommandForm::BisNumeric ||
        !facts.progressionKnown || !facts.commanderLevel || facts.commanderLevel > 60 ||
        facts.rawStage >= PlayerbotsAutoGearCap::TbcEntryStage || facts.effectiveStage > facts.rawStage)
        return input;

    input.playerContext = input.progressionContext = true;
    input.rawStage = facts.rawStage;
    input.effectiveStage = facts.effectiveStage;
    input.policy = ApprovedCapPolicy();
    input.scoreLimit = scoreLimit;

    bool const leveling = facts.commanderLevel < 60;
    input.mode = ModeForForm(form, leveling, facts.rawStage > 0);
    input.senderAverage = leveling ? facts.levelingAverage : facts.occupiedSlotAverage;
    input.senderSampleKnown = input.senderAverage != 0;
    if (form == CommandForm::Match)
    {
        input.matchAverage = facts.matchAverage;
        input.matchSampleKnown = facts.matchAverage != 0;
    }
    return input;
}
}  // namespace PlayerbotsAutoGearSelection

#endif
