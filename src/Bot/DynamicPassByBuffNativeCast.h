/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_CAST_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_CAST_H

#include "DynamicPassByBuffAttempt.h"
#include "DynamicPassByBuffIPBridge.h"
#include "DynamicPassByBuffNativeAuras.h"
#include "DynamicPassByBuffRetirement.h"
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

#if defined(COSMIC_SPELL_CAST_RETIREMENT_RECEIPT_VERSION) && COSMIC_SPELL_CAST_RETIREMENT_RECEIPT_VERSION == 1
    // Final synchronous guard for the native attempt. Caller must bind to
    // the same current coordinator, reserve and consume exactly once first.
    // Rechecks identity, progression, aura and caster state immediately
    // before normal Core casting. No generic PlayerbotAI cast helper.
    template<std::size_t Capacity>
    inline NativeOutcome BeginNativeBuff(Player* bot, Player* target,
                                         std::uint32_t spell, Reservation token,
                                         NativeCastProof const& proof, float radius,
                                         RetirementTracker<SpellCastRetirementReceipt, Capacity>& tracker)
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
        auto receipt = tracker.Track(token);
        if (!receipt)
            return NativeOutcome::NotStarted;
        CastSpellExtraArgs args(TRIGGERED_NONE);
        args.RetirementReceipt = receipt;
        SpellCastResult const result = bot->CastSpell(target, spell, args);

        // A rejected prepare or exact retirement is terminal, not proof
        // that an aura was applied. Never discard a claimed pending receipt.
        // AttemptOne settles synchronous terminal results; the owning
        // coordinator polls unresolved receipts before subsequent attempts.
        if (tracker.ForgetResolved(token, result != SPELL_CAST_OK))
            return NativeOutcome::ConfirmedTerminal;
        return NativeOutcome::PendingOrUnknown;
    }
#endif
}
#endif
