/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_RUNTIME_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_RUNTIME_H

#include "DynamicPassByBuffUpdateScope.h"
#if COSMIC_DYNAMIC_PASS_BY_BUFF_RUNTIME_AVAILABLE
#include "DynamicPassByBuffDiagnostics.h"
#include "DynamicPassByBuffNativeCast.h"
#include "DynamicPassByBuffNativeNearby.h"
#include "DynamicPassByBuffNativeRoles.h"
#include "DynamicPassByBuffScheduling.h"

namespace DynamicPassByBuff
{
    // Only an explicitly reviewed policy may enable unsolicited reactive
    // damage. Current context does not predict future combat or CC choices.
    inline bool ReadThornsContext(Player* bot, Player* target)
    {
#if defined(COSMIC_DYNAMIC_PASS_BY_BUFF_THORNS_CONTEXT_VERIFIED) && COSMIC_DYNAMIC_PASS_BY_BUFF_THORNS_CONTEXT_VERIFIED == 1
        if (!Present(bot) || !Present(target) || bot->FindMap() != target->FindMap())
            return false;
        return SafeReactiveContext({true,
            !bot->IsInCombat() && !target->IsInCombat(),
            !bot->IsPvP() && !target->IsPvP() && !bot->IsFFAPvP() && !target->IsFFAPvP(),
            !bot->duel && !target->duel, !target->GetGroup(),
            !target->GetTarget() && !target->IsNonMeleeSpellCast(true, false, false, false, false) &&
                !target->GetCurrentSpell(CURRENT_MELEE_SPELL),
            !target->GetPet() && !target->GetCharm() && !target->GetGuardianPet()});
#else
        (void)bot;
        (void)target;
        return false;
#endif
    }

    struct NativeRuntimeState
    {
        NearbyEncounterState<> encounters;
    };

    // Called only on the synchronous, owning player-update path. Neither
    // the state nor the coordinator retains native player/map pointers.
    // Route proof is refreshed immediately before selection and dispatch.
    template<class ReadIdle>
    bool RunNativeIdleTick(Player* bot, NativeRuntimeState& state,
                           ReadIdle readIdle)
    {
        if (!CanSchedule(readIdle()) || !ScopedPlayerUpdate::Owns(bot) ||
            !Present(bot) || bot->HasPendingTeleport() || !bot->FindMap()->IsWorldMap())
        {
            RecordDiagnostic(Diagnostic::ScanPreconditionsRejected);
            return false;
        }
        Caster const caster = ReadCasterClass(*bot);
        if (caster == Caster::Other)
            return false;

        using Shared = Coordinator<SpellCastRetirementReceipt>;
        auto const now = Shared::Now();
        if (!state.encounters.BeginScan(now, bot->GetGUID().GetRawValue()))
        {
            RecordDiagnostic(Diagnostic::ScanDeferred);
            return false;
        }
        Map const* map = bot->FindMap();
        // World maps have a stable map/instance key for the current process.
        // A new map key does not establish departure on its first scan.
        std::uint64_t const domain = (std::uint64_t(map->GetId()) << 32) |
            (std::uint64_t(map->GetInstanceId()) + 1);

        RecordDiagnostic(Diagnostic::ScanStarted);
        NativeNearbyVisitor visitor(*bot);
        if (!CollectNativeNearby(bot, visitor, true, true))
        {
            RecordDiagnostic(Diagnostic::ScanFailed);
            return false; // partial overflow or transitional state: no cast
        }
        auto const candidates = state.encounters.Apply(visitor.snapshot, now, domain);
        if (!candidates[0].key)
            RecordDiagnostic(Diagnostic::NoShortlist);
        for (auto const& nearby : candidates)
        {
            if (!nearby.key || !CanSchedule(readIdle()))
                break;
            Player* target = visitor.Resolve(nearby.key);
            if (!Present(target) || target->HasPendingTeleport() ||
                target->FindMap() != map || bot->FindMap() != map ||
                target->GetGUID().GetRawValue() != nearby.key ||
                bot->GetExactDistSq(*target) > DetectionRadius * DetectionRadius)
            {
                RecordDiagnostic(Diagnostic::TargetInvalid);
                continue;
            }
            auto const originalLogin = ReadLoginProof(bot, target);
            if (!originalLogin.botEpoch || !originalLogin.humanEpoch)
            {
                RecordDiagnostic(Diagnostic::LoginInvalid);
                continue;
            }

            auto readProof = [&]()
            {
                NativePairProof proof;
                auto const idle = readIdle();
                auto const login = ReadLoginProof(bot, target);
                bool const same = SameLoginProof(originalLogin, login);
                proof.enabled = idle.requested && idle.compatibleBuild;
                proof.verifiedAutonomousRandomBot = same && idle.verifiedAutonomous;
                proof.verifiedHumanWithoutBotAI = same;
                proof.priorityAndRouteSafe = CanSchedule(idle);
                proof.progressionAllowed = VanillaPairAllowed(
                    ReadVanillaProgression(bot, target, idle.owningMap && idle.configReadSafe));
                // Native pair guard also requires matching flags, same faction
                // and non-FFA; no new PvP permission is introduced here.
                proof.pvpAllowed = true;
                return proof;
            };

            auto readEncounter = [&]()
            {
                return ReadNativePair(bot, target, readProof(), DetectionRadius);
            };
            auto evaluate = [&](Rank const& rank)
            {
                auto const idle = readIdle();
                if (!CanSchedule(idle) ||
                    !SameLoginProof(originalLogin, ReadLoginProof(bot, target)) ||
                    !Priority(caster, rank.family, ReadRecipient(target, ReadThornsContext(bot, target))))
                    return CandidateFacts{};
                auto const facts = ReadNativeCandidate(bot, target, rank,
                    ReadVanillaProgression(bot, target, idle.owningMap && idle.configReadSafe),
                    idle.safeRoute);
                if (!facts.eraLegal || !facts.known || facts.nativeRank != rank.id)
                    RecordDiagnostic(Diagnostic::RankRejected);
                else if (!facts.instantSingleTarget)
                    RecordDiagnostic(Diagnostic::ShapeRejected);
                else if (!facts.nativeCastAllowed || !facts.preservesRouteAndState)
                    RecordDiagnostic(Diagnostic::CastPreflightRejected);
                else if (!CanChoose(rank, facts))
                    RecordDiagnostic(Diagnostic::AuraRejected);
                return facts;
            };

            // First complete a read-only selection; do not allocate the
            // global coordinator for scans with no possible candidate.
            auto encounter = readEncounter();
            encounter.encounterAttemptAvailable = state.encounters.ledger.CanAttempt(nearby.key, now);
            auto const role = ReadRecipient(target, ReadThornsContext(bot, target)); // reactive context is rechecked before dispatch
            if (!Eligible(encounter))
            {
                if (!encounter.progressionAllowed)
                    RecordDiagnostic(Diagnostic::PairProgression);
                else if (!encounter.friendlyAndVisible)
                    RecordDiagnostic(Diagnostic::PairVisibility);
                else if (!encounter.pvpAllowed)
                    RecordDiagnostic(Diagnostic::PairPvP);
                else if (!encounter.inRangeAndLineOfSight)
                    RecordDiagnostic(Diagnostic::PairRange);
                else
                    RecordDiagnostic(Diagnostic::PairOther);
            }
            if (!Choose(encounter, caster, role, evaluate))
                continue;
            RecordDiagnostic(Diagnostic::Selected);

            auto& shared = Shared::Instance();
            bool dispatchReached = false;
            auto beginCast = [&](std::uint32_t spell, Reservation token)
            {
                auto const idle = readIdle();
                auto const* rank = FindVanillaRank(spell);
                if (!rank || !CanSchedule(idle) ||
                    !Priority(caster, rank->family, ReadRecipient(target, ReadThornsContext(bot, target))))
                    return NativeOutcome::NotStarted;
                NativeCastProof proof;
                proof.pair = readProof();
                proof.originalLogin = originalLogin;
                proof.owningDomainAndConfigSafe = idle.owningMap && idle.configReadSafe;
                // Exact receipt API plus the process-lifetime shared
                // coordinator; still subject to native lifecycle validation.
                proof.terminalTrackingReady = true;
                dispatchReached = true;
                return BeginNativeBuff(bot, target, spell, token, proof, DetectionRadius, shared);
            };
            auto const result = AttemptOne(state.encounters.ledger, shared,
                nearby.key, now, caster, role, readEncounter, evaluate, beginCast);
            switch (result.status)
            {
                case AttemptStatus::Contended: RecordDiagnostic(Diagnostic::AttemptContended); break;
                case AttemptStatus::Cancelled: RecordDiagnostic(Diagnostic::AttemptCancelled); break;
                case AttemptStatus::Pending: RecordDiagnostic(Diagnostic::AttemptPending); break;
                case AttemptStatus::Settled: RecordDiagnostic(Diagnostic::AttemptSettled); break;
                case AttemptStatus::Skipped: break;
            }
            // Never continue through borrowed pointers after dispatch:
            // native scripts could have changed player/map state.
            if (result.status != AttemptStatus::Skipped)
                return dispatchReached;
        }
        return false;
    }
}
#endif
#endif
