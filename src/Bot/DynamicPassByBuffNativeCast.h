/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_CAST_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_CAST_H

#include "DynamicPassByBuffAttempt.h"
#include "DynamicPassByBuffDiagnostics.h"
#include "DynamicPassByBuffIPBridge.h"
#include "DynamicPassByBuffNativeAuras.h"
#include "DynamicPassByBuffCoordinator.h"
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

    // Non-mutating conservative resource/shape preflight. Do not call the
    // generic AI CanCastSpell (it accepts movement/form failures), or
    // CalcPowerCost/ApplySpellMod merely for ranking (charged spell mods).
    // Actual normal Spell::prepare remains the final cast authority.
    inline CandidateFacts ReadNativeCandidate(Player* bot, Player* target,
                                               Rank const& rank,
                                               ProgressionFacts const& progression,
                                               bool safeRoute)
    {
        CandidateFacts facts;
        if (!safeRoute || !Present(bot) || !Present(target) ||
            bot->FindMap() != target->FindMap() ||
            !VanillaRankAllowed(progression, rank))
            return facts;

        facts.nativeRank = ReadNativeRank(bot, target, rank);
        facts.known = bot->HasSpell(rank.id);
        facts.eraLegal = true;
        if (facts.nativeRank != rank.id || !facts.known)
            return facts;

        auto const* info = sSpellMgr->GetSpellInfo(rank.id);
        if (!info || !IsNativeSingleTargetBuff(*info) ||
            (info->AuraInterruptFlags & AURA_INTERRUPT_FLAG_NOT_SEATED) ||
            (info->FacingCasterFlags & SPELL_FACING_FLAG_INFRONT &&
                !bot->HasInArc(3.14159265f, target)))
            return facts;
        facts.instantSingleTarget = true;
        facts.preservesRouteAndState = PreservesCasterAuras(*bot, *info);
        if (!facts.preservesRouteAndState || info->PowerType != POWER_MANA ||
            info->HasAttribute(SPELL_ATTR1_USE_ALL_MANA) ||
            bot->GetGlobalCooldownMgr().HasGlobalCooldown(info) ||
            !bot->_IsValidAssistTarget(target, info) ||
            target->IsImmunedToSpell(info))
            return facts;

        // Use unmodified base mana/range as a conservative filter. Actual
        // spell modifiers, reagents and cost validation run only in prepare.
        std::uint64_t const baseCost = std::uint64_t(info->ManaCost) +
            std::uint64_t(bot->GetCreateMana()) * info->ManaCostPercentage / 100;
        float const maxRange = info->GetMaxRange(true);
        if (!bot->GetMaxPower(POWER_MANA) ||
            baseCost > bot->GetPower(POWER_MANA) ||
            !(maxRange > 0.0f) ||
            !bot->IsWithinDistInMap(target, maxRange) ||
            !bot->IsWithinLOSInMap(target))
            return facts;

        facts.nativeCastAllowed = true; // preliminary, NOT a CheckCast result
#if defined(COSMIC_DYNAMIC_PASS_BY_BUFF_UPGRADE_VERIFIED) && COSMIC_DYNAMIC_PASS_BY_BUFF_UPGRADE_VERIFIED == 1
        // Explicitly separate from ordinary runtime activation. The pinned
        // global script modifier/duration hooks, actual amount and native
        // replacement behavior must be tested before setting this switch.
        auto const predicted = PreviewNativeScalarBuff(*bot, *info);
        facts.aura = ReadNativeAuraAssessment(*bot, *target, *info, predicted, ValidEffects(predicted));
#else
        facts.aura = ReadNativeAuraAssessment(*bot, *target, *info);
#endif
        return facts;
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
    template<class Tracker>
    inline NativeOutcome BeginNativeBuff(Player* bot, Player* target,
                                         std::uint32_t spell, Reservation token,
                                         NativeCastProof const& proof, float radius,
                                         Tracker& tracker)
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
        if (!Eligible(pair))
            return NativeOutcome::NotStarted;
        auto const candidate = ReadNativeCandidate(bot, target, *rank, progression,
            proof.pair.priorityAndRouteSafe);
        if (!CanChoose(*rank, candidate))
            return NativeOutcome::NotStarted;
#if !defined(COSMIC_DYNAMIC_PASS_BY_BUFF_UPGRADE_VERIFIED) || COSMIC_DYNAMIC_PASS_BY_BUFF_UPGRADE_VERIFIED != 1
        if (candidate.aura != AuraAssessment::MissingAndNonConflicting)
            return NativeOutcome::NotStarted;
#endif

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
        RecordDiagnostic(result == SPELL_CAST_OK ? Diagnostic::NativeCastOK :
            Diagnostic::NativeCastRejected);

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
