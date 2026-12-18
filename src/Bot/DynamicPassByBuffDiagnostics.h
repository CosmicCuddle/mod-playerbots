/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_DIAGNOSTICS_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_DIAGNOSTICS_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace DynamicPassByBuff
{
    // Optional aggregate observations. No GUIDs, names, pointers, allocation
    // on map workers, gameplay decisions or extra database queries.
    enum class Diagnostic : std::size_t
    {
        CasterTick,
        OutsideOwnerUpdate,
        MinimalActivity,
        OrdinaryBusy,
        IPUnavailable,
        NotAutonomous,
        CombatOrEngine,
        PendingPriority,
        UnsafeRoute,
        OtherIdleReject,
        Scheduled,
        ScanStarted,
        ScanFailed,
        NoShortlist,
        TargetInvalid,
        LoginInvalid,
        PairProgression,
        PairVisibility,
        PairPvP,
        PairRange,
        PairOther,
        RankRejected,
        ShapeRejected,
        CastPreflightRejected,
        AuraRejected,
        Selected,
        AttemptContended,
        AttemptCancelled,
        AttemptPending,
        AttemptSettled,
        NativeCastOK,
        NativeCastRejected,
        ScanPreconditionsRejected,
        ScanDeferred,
        QueueExecutionBlocked,
        QueuePrerequisitesBlocked,
        BGStrategyNoOpDiscarded,
        Count
    };

#if defined(COSMIC_DYNAMIC_PASS_BY_BUFF_DIAGNOSTICS_ENABLED) && COSMIC_DYNAMIC_PASS_BY_BUFF_DIAGNOSTICS_ENABLED == 1
    inline constexpr bool DiagnosticsEnabled = true;
#else
    inline constexpr bool DiagnosticsEnabled = false;
#endif

    inline constexpr std::size_t DiagnosticCount = static_cast<std::size_t>(Diagnostic::Count);
    inline std::array<std::atomic<std::uint64_t>, DiagnosticCount> DiagnosticCounts{};
    inline constexpr std::array<char const*, DiagnosticCount> DiagnosticNames = {{
        "caster_tick",
        "outside_owner_update",
        "minimal_activity",
        "ordinary_busy",
        "ipunavailable",
        "not_autonomous",
        "combat_or_engine",
        "pending_priority",
        "unsafe_route",
        "other_idle_reject",
        "scheduled",
        "scan_started",
        "scan_failed",
        "no_shortlist",
        "target_invalid",
        "login_invalid",
        "pair_progression",
        "pair_visibility",
        "pair_pv_p",
        "pair_range",
        "pair_other",
        "rank_rejected",
        "shape_rejected",
        "cast_preflight_rejected",
        "aura_rejected",
        "selected",
        "attempt_contended",
        "attempt_cancelled",
        "attempt_pending",
        "attempt_settled",
        "native_cast_ok",
        "native_cast_rejected",
        "scan_preconditions_rejected",
        "scan_deferred",
        "queue_execution_blocked",
        "queue_prerequisites_blocked",
        "bg_strategy_noop_discarded"
    }};

    inline void RecordDiagnostic(Diagnostic kind) noexcept
    {
        if constexpr (DiagnosticsEnabled)
            DiagnosticCounts[static_cast<std::size_t>(kind)].fetch_add(1, std::memory_order_relaxed);
    }

    // At most one ordinary-action key sample per 10 seconds process-wide.
    // The caller logs only the action key, not a bot/player identity.
    inline std::atomic<std::uint64_t> NextQueueSample{0};

    inline bool TakeQueueSample(std::uint64_t now) noexcept
    {
        if constexpr (!DiagnosticsEnabled)
            return false;
        auto next = NextQueueSample.load(std::memory_order_relaxed);
        return now >= next && NextQueueSample.compare_exchange_strong(
            next, now + 10000, std::memory_order_relaxed);
    }

    // World thread only. Independent interval snapshots, not a synchronized
    // funnel: candidate evaluations/rechecks can outnumber encounter counts.
    inline std::string DrainDiagnostics()
    {
        if constexpr (!DiagnosticsEnabled)
            return {};
        std::string result;
        for (std::size_t i = 0; i < DiagnosticCount; ++i)
        {
            if (i)
                result += ' ';
            result += DiagnosticNames[i];
            result += '=';
            result += std::to_string(DiagnosticCounts[i].exchange(0, std::memory_order_relaxed));
        }
        return result;
    }
}
#endif
