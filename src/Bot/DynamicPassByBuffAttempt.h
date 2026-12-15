/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_ATTEMPT_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_ATTEMPT_H

#include "DynamicPassByBuffEncounter.h"

namespace DynamicPassByBuff
{
    enum class AttemptStatus : std::uint8_t
    {
        Skipped, Contended, Cancelled, Settled, Pending
    };

    enum class NativeOutcome : std::uint8_t
    {
        // These are terminal only if confirmed by the native adapter.
        NotStarted, ConfirmedTerminal, PendingOrUnknown
    };

    struct AttemptResult
    {
        AttemptStatus status = AttemptStatus::Skipped;
        std::uint32_t spell = 0;
        Reservation token{}; // returned only when unresolved
    };

    constexpr Rank const* FindVanillaRank(std::uint32_t spell)
    {
        for (auto const& rank : VanillaRanks)
            if (rank.id == spell)
                return &rank;
        return nullptr;
    }

    // Value-only orchestration for one candidate on the owning map, using
    // a shared reservation coordinator that survives map changes.
    // Callbacks are synchronous and nonthrowing by contract. They must not
    // retain native pointers, move the bot, perform DB work, or bypass native
    // cast validation. The caller must bind the ledger, coordinator and
    // callbacks to the same current bot/target incarnation and map domain.
    // In particular a pending token must not cross coordinator lifetimes.
    //
    // readEncounter(): freshly verified encounter facts
    // evaluate(rank): fresh candidate-specific native facts and aura assessment
    // beginCast(spell, token): one normal native attempt, reports terminal proof
    //
    // The scheduler must first perform bounded observations and select a
    // recipient. This function does not initiate scans or choose another target.
    template<std::size_t Encounters, class Shared,
             class ReadEncounter, class Evaluate, class BeginCast>
    AttemptResult AttemptOne(EncounterLedger<Encounters>& ledger,
                             Shared& shared,
                             PlayerKey target, Tick now, Caster caster,
                             Recipient const& recipient, ReadEncounter readEncounter,
                             Evaluate evaluate, BeginCast beginCast)
    {
        if (!target || !ledger.CanAttempt(target, now))
            return {};

        auto facts = readEncounter();
        facts.encounterAttemptAvailable = ledger.CanAttempt(target, now);
        std::uint32_t const chosen = Choose(facts, caster, recipient, evaluate);
        Rank const* rank = FindVanillaRank(chosen);
        if (!rank)
            return {};

        Reservation const token = shared.TryAcquire(target, rank->family, now);
        if (!token)
        {
            // A competing or saturated reservation skips this encounter.
            // No repeated contention polling, fallback cast or pursuit.
            if (!ledger.Consume(target, now))
                return {};
            return {AttemptStatus::Contended, chosen, {}};
        }

        // Repeat ALL eligibility and candidate checks after reservation.
        // No selection of a different rank/family after this point.
        facts = readEncounter();
        facts.encounterAttemptAvailable = ledger.CanAttempt(target, now);
        if (!Eligible(facts) || !CanChoose(*rank, evaluate(*rank)))
        {
            if (shared.Settle(token, now)) // no cast has been started
                return {AttemptStatus::Cancelled, chosen, {}};
            return {AttemptStatus::Pending, chosen, token};
        }

        if (!ledger.Consume(target, now))
        {
            if (shared.Settle(token, now))
                return {AttemptStatus::Cancelled, chosen, {}};
            return {AttemptStatus::Pending, chosen, token};
        }

        NativeOutcome const outcome = beginCast(chosen, token);
        if (outcome == NativeOutcome::NotStarted ||
            outcome == NativeOutcome::ConfirmedTerminal)
        {
            if (shared.Settle(token, now))
                return {AttemptStatus::Settled, chosen, {}};
        }

        // Unknown result or failed settlement remains reserved. Only exact
        // terminal evidence permits release; no timer-based eviction.
        return {AttemptStatus::Pending, chosen, token};
    }
}
#endif
