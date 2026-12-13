/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_VANILLA_CANDIDATE_SELECTION_H
#define PLAYERBOTS_AUTOGEAR_VANILLA_CANDIDATE_SELECTION_H

#include <cstdint>

#include "AutoGearCommandEligibility.h"
#include "AutoGearEquipmentEligibility.h"
#include "AutoGearSlotPolicy.h"
#include "AutoGearSourceAccess.h"

namespace PlayerbotsAutoGearSelection
{
struct VanillaEquipmentCandidate
{
    std::uint32_t entry = 0;
    std::uint32_t itemLevel = 0;
    std::uint32_t requiredLevel = 0;
    std::uint32_t quality = 0;
    std::uint8_t slot = 0;
    bool usable = false;  // Supplied by the caller's ordinary item-use checks.
};

struct VanillaCandidateContext
{
    CommandForm form = CommandForm::Plain;
    CapInput capInput{};
    std::uint32_t botLevel = 0;
    std::uint32_t qualityLimit = 0;
};

// The caller supplies a cap policy and a source filter for the same verified effective stage.
// If using a blocked set, it must come from that filter's index, stage and gates.
// Passing this prefilter only admits a row to consideration by the native equip checks.
[[nodiscard]] inline bool PassesVanillaTemplateRules(VanillaEquipmentCandidate const& candidate,
                                                     VanillaCandidateContext const& context,
                                                     PlayerbotsAutoGearSlots::Layout const& slots)
{
    if (context.capInput.rawStage >= PlayerbotsAutoGearCap::TbcEntryStage || !context.botLevel ||
        candidate.requiredLevel > context.botLevel)
        return false;

    CapResult const cap = ResolveCommandEligibility(context.form, context.capInput);
    if (cap.preserve)
        return false;

    switch (context.form)
    {
        case CommandForm::Plain:
            return PlayerbotsAutoGearExec::IsCombatSlot(candidate.slot) &&
                   PlayerbotsAutoGearSlots::SearchAtLevel(context.botLevel, candidate.slot, slots) &&
                   PlayerbotsAutoGearCap::AllowsRawItemLevel(candidate.itemLevel, cap.cap) &&
                   candidate.quality <= context.qualityLimit;
        case CommandForm::Bis:
            return PlayerbotsAutoGearSlots::AllowsBisSlot(context.botLevel, candidate.slot, slots) &&
                   PlayerbotsAutoGearExec::AllowsBisCandidate(candidate.slot, candidate.itemLevel, candidate.quality,
                                                              cap.cap, context.qualityLimit);
        default:
            return false;
    }
}

[[nodiscard]] inline bool PassesVanillaTemplatePrefilter(VanillaEquipmentCandidate const& candidate,
                                                         VanillaCandidateContext const& context,
                                                         PlayerbotsAutoGearSlots::Layout const& slots,
                                                         PlayerbotsAutoGearSourceAccess::Filter const& sources)
{
    return sources.effectiveStage == context.capInput.effectiveStage &&
           PassesVanillaTemplateRules(candidate, context, slots) && sources.Allows(candidate.entry);
}

[[nodiscard]] inline bool AllowsVanillaCandidate(VanillaEquipmentCandidate const& candidate,
                                                 VanillaCandidateContext const& context,
                                                 PlayerbotsAutoGearSlots::Layout const& slots,
                                                 PlayerbotsAutoGearSourceAccess::Filter const& sources)
{
    return candidate.usable && PassesVanillaTemplatePrefilter(candidate, context, slots, sources);
}
}  // namespace PlayerbotsAutoGearSelection

#endif
