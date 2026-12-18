/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_FACTS_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_FACTS_H

#include "DynamicPassByBuffPolicy.h"
#include "AccountMgr.h"
#include "Map.h"
#include "Player.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "WorldSession.h"

namespace DynamicPassByBuff
{
    // Only a current, owning-map adapter can supply these proofs.
    // Deliberately do not call RandomPlayerbotMgr::IsRandomBot from map workers:
    // its currentBots set is mutable and has no dedicated reader lock.
    struct NativePairProof
    {
        bool enabled = false;
        bool verifiedAutonomousRandomBot = false;
        bool verifiedHumanWithoutBotAI = false;
        bool progressionAllowed = false;
        bool priorityAndRouteSafe = false;
        bool pvpAllowed = false;
    };

    inline bool Present(Player const* player)
    {
        return player && player->IsInWorld() && player->IsAlive() &&
            !player->IsDuringRemoveFromWorld() && !player->IsBeingTeleported() &&
            !player->HasDelayedTeleport() &&
            player->FindMap() && player->GetSession() &&
            !player->GetSession()->IsLoggingOut() && !player->IsGameMaster();
    }

    // Read-only preliminary facts. Recompute on owning map immediately before
    // any cast. No calls into DB, AI movement, spell prepare or queued work.
    inline EncounterFacts ReadNativePair(Player* bot, Player* target,
                                         NativePairProof const& proof, float radius)
    {
        EncounterFacts f;
        f.enabled = proof.enabled;
        if (!proof.enabled || !Present(bot) || !Present(target) || bot == target ||
            !(radius > 0.0f && radius <= 40.0f))
            return f;
        f.verifiedAutonomousRandomBot = proof.verifiedAutonomousRandomBot &&
            bot->GetSession()->IsHeadless() && !bot->GetGroup();
        f.verifiedHuman = proof.verifiedHumanWithoutBotAI &&
            !target->GetSession()->IsHeadless() &&
            AccountMgr::IsPlayerAccount(target->GetSession()->GetSecurity());
        f.bothPresentAlive = true;
        f.allowedOpenWorld = bot->FindMap() == target->FindMap() &&
            bot->FindMap()->IsWorldMap();
        if (!f.allowedOpenWorld)
            return f;
        f.friendlyAndVisible = bot->GetTeamId(true) == target->GetTeamId(true) &&
            bot->InSamePhase(target) && target->InSamePhase(bot) &&
            bot->IsFriendlyTo(target) && target->IsFriendlyTo(bot) &&
            bot->CanSeeOrDetect(target) && target->CanSeeOrDetect(bot);
        f.outsideSameGroup = !bot->IsInSameRaidWith(target);
        // Conservative first runtime scope: skip form-dependent, mounted,
        // seated, controlled, in-flight or busy casters; no state changes.
        f.safeIdleCastState = proof.priorityAndRouteSafe &&
            !bot->IsInCombat() && !target->IsInCombat() &&
            !bot->IsMounted() && !bot->IsInFlight() && !bot->GetTransport() &&
            !bot->GetVehicle() && !target->IsInFlight() && !target->GetTransport() &&
            !target->GetVehicle() && !bot->duel && !target->duel &&
            bot->IsStandState() && static_cast<unsigned>(bot->GetShapeshiftForm()) == 0 &&
            !bot->HasUnitState(UNIT_STATE_LOST_CONTROL) &&
            !bot->GetCurrentSpell(CURRENT_MELEE_SPELL) &&
            !bot->IsNonMeleeSpellCast(true, false, false, false, false);
        f.progressionAllowed = proof.progressionAllowed;
        // Conservative same-faction, non-FFA, matching PvP flag policy.
        // Native spell checks must still independently authorise the cast.
        f.pvpAllowed = proof.pvpAllowed && !bot->IsFFAPvP() &&
            !target->IsFFAPvP() && bot->IsPvP() == target->IsPvP();
        f.inRangeAndLineOfSight = bot->IsWithinDistInMap(target, radius) &&
            bot->IsWithinLOSInMap(target);
        return f; // encounter availability supplied by ledger, never assumed
    }

    // The catalogue supplies an exact candidate. Preserve Core downranking
    // and OnBeforeAuraRankForLevel overrides; never use an unlearned rank.
    // This is a preliminary rank/shape guard, not the native cast decision.
    inline std::uint32_t ReadNativeRank(Player* bot, Player* target, Rank const& candidate)
    {
        if (!Present(bot) || !Present(target) || bot->FindMap() != target->FindMap() ||
            !bot->HasSpell(candidate.id))
            return 0;
        SpellInfo const* info = sSpellMgr->GetSpellInfo(candidate.id);
        if (!info || info->IsPassive() || !info->IsPositive() || info->IsChanneled() ||
            info->CalcCastTime() != 0 || bot->HasSpellCooldown(candidate.id))
            return 0;
        SpellInfo const* selected = info->GetAuraRankForLevel(target->GetLevel());
        if (!selected || selected->Id != candidate.id)
            return 0;
        return selected->Id;
    }

    // Intentionally no CandidateFacts builder that guesses aura stacking,
    // progression, target shape or native CheckCast safety. Until those
    // adapters exist, their default false/Unknown facts prevent casting.
}
#endif
