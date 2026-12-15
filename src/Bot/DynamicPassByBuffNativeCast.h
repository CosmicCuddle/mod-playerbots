/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_CAST_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_CAST_H

#include "DynamicPassByBuffAttempt.h"
#include "DynamicPassByBuffIPBridge.h"
#include "DynamicPassByBuffNativeAuras.h"
#include "SpellDefines.h"

namespace DynamicPassByBuff
{
    // This does not mutate caster auras or use a triggered spell to avoid
    // losing them. It simply declines to cast in an unsafe state.
    inline bool PreservesCasterAuras(Player const& bot, SpellInfo const& info)
    {
        if (bot.HasAuraType(SPELL_AURA_MOD_STEALTH) ||
            bot.HasAuraType(SPELL_AURA_MOD_INVISIBILITY))
            return false;
        if (!info.IsBreakingStealth())
            return true;
        if (bot.GetAppliedAuras().size() > MaxNativeAuraApplications)
            return false;
        for (auto const& item : bot.GetAppliedAuras())
        {
            auto const* app = item.second;
            if (!app || !app->GetBase() || !app->GetBase()->GetSpellInfo())
                return false;
            if (app->GetBase()->GetSpellInfo()->AuraInterruptFlags &
                (AURA_INTERRUPT_FLAG_CAST | AURA_INTERRUPT_FLAG_SPELL_ATTACK))
                return false;
        }
        return true;
    }

    struct NativeCastProof
    {
        NativePairProof pair{};
        LoginProof originalLogin{};
        bool owningDomainAndConfigSafe = false;
        // Must positively establish exact spell terminal observation,
        // reservation ownership and map teardown handling. No implementation
        // supplies this proof yet. Never infer it from a timeout.
        bool terminalTrackingReady = false;
    };

    // Final synchronous guard for the native attempt. Caller must bind to
    // the same current coordinator, reserve and consume exactly once first.
    // Rechecks identity, progression, aura and caster state immediately
    // before normal Core casting. No generic PlayerbotAI cast helper.
    inline NativeOutcome BeginNativeBuff(Player* bot, Player* target,
                                         std::uint32_t spell, Reservation token,
                                         NativeCastProof const& proof, float radius)
    {
        if (!proof.owningDomainAndConfigSafe || !proof.terminalTrackingReady ||
            !token || !Present(bot) || !Present(target) ||
            token.target != target->GetGUID().GetRawValue())
            return NativeOutcome::NotStarted;

        Rank const* rank = FindVanillaRank(spell);
        if (!rank || token.bucket != ReservationBucket(rank->family) ||
            !SameLoginProof(proof.originalLogin, ReadLoginProof(bot, target)))
            return NativeOutcome::NotStarted;

        auto const progression = ReadVanillaProgression(bot, target,
            proof.owningDomainAndConfigSafe);
        if (!VanillaRankAllowed(progression, *rank))
            return NativeOutcome::NotStarted;

        auto pair = ReadNativePair(bot, target, proof.pair, radius);
        pair.encounterAttemptAvailable = true; // coordinator already consumed it
        if (!Eligible(pair) || ReadNativeRank(bot, target, *rank) != spell)
            return NativeOutcome::NotStarted;

        auto const* info = sSpellMgr->GetSpellInfo(spell);
        if (!info || !IsNativeSingleTargetBuff(*info) ||
            !PreservesCasterAuras(*bot, *info) ||
            ReadNativeAuraAssessment(*bot, *target, *info) !=
                AuraAssessment::MissingAndNonConflicting)
            return NativeOutcome::NotStarted;

        // Core Spell::prepare handles real mana, reagents, GCD, cooldown,
        // range, facing, spell scripts and all other native restrictions.
        // No triggered flags, selection change, move/stop, stand or form
        // changes are requested by this adapter.
        SpellCastResult const result = bot->CastSpell(target, spell,
            CastSpellExtraArgs(TRIGGERED_NONE));

        // A rejected prepare is terminal, not a success. SPELL_CAST_OK
        // only means the prepare call accepted the request, and is not
        // evidence of impact or terminal settlement. Hold reservation
        // until an exact native observer confirms completion/cancellation.
        return result == SPELL_CAST_OK ? NativeOutcome::PendingOrUnknown :
            NativeOutcome::ConfirmedTerminal;
    }
}
#endif
