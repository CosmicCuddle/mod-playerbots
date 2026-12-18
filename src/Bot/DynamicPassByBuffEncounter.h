/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_ENCOUNTER_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_ENCOUNTER_H

#include "DynamicPassByBuffPolicy.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace DynamicPassByBuff
{
    using Tick = std::uint64_t; // monotonic milliseconds, supplied by adapter
    using PlayerKey = std::uint64_t; // full stable player GUID, never a pointer

    inline constexpr Tick DefaultScanInterval = 5000;
    inline constexpr Tick DefaultBotAttemptInterval = 30000;
    inline constexpr Tick DefaultReentryCooldown = 120000;
    inline constexpr Tick DefaultSettledHold = 5000;

    constexpr bool Elapsed(Tick now, Tick since, Tick interval)
    {
        return now >= since && now - since >= interval;
    }

    struct Timing
    {
        Tick scan = DefaultScanInterval;
        Tick botAttempt = DefaultBotAttemptInterval;
        Tick reentry = DefaultReentryCooldown;
        Tick settledHold = DefaultSettledHold;

        constexpr bool Valid() const
        {
            // Reject unsafe/unbounded values; configuration adapter must fail closed.
            return scan >= 1000 && scan <= 60000 &&
                botAttempt >= 5000 && botAttempt <= 600000 &&
                reentry >= botAttempt && reentry <= 3600000 &&
                settledHold >= 1000 && settledHold <= 60000;
        }
    };

    enum class Observation : std::uint8_t
    {
        Present, ConfirmedDeparted, Unknown
    };

    // One ledger per verified autonomous bot. Own it on the map thread.
    // No per-tick heap allocation, no pointer storage, no eviction of a
    // present or cooling-down encounter. Saturation skips new targets.
    template<std::size_t Capacity = 64>
    class EncounterLedger
    {
        static_assert(Capacity > 0, "nonempty encounter ledger");
        struct Entry
        {
            PlayerKey player = 0;
            bool present = false;
            bool attempted = false;
            Tick attemptedAt = 0;
        };

    public:
        explicit constexpr EncounterLedger(Timing timing = {}) : timing_(timing) {}

        // BeginScan controls expensive observation. The adapter should stagger
        // first scans externally and never treat a partial scan as departure.
        bool BeginScan(Tick now)
        {
            if (!Advance(now) || (scanned_ && !Elapsed(now, lastScan_, timing_.scan)))
                return false;
            scanned_ = true;
            lastScan_ = now;
            Reclaim(now);
            return true;
        }

        bool Observe(PlayerKey player, Observation observation, Tick now)
        {
            if (!player || (observation != Observation::Present &&
                observation != Observation::ConfirmedDeparted) || !Advance(now))
                return false;
            Reclaim(now);
            Entry* entry = Find(player);
            if (observation == Observation::ConfirmedDeparted)
            {
                if (!entry)
                    return false;
                entry->present = false;
                Reclaim(now);
                return true;
            }

            if (entry)
            {
                // A real departure is required in addition to the cooldown.
                if (!entry->present && entry->attempted &&
                    Elapsed(now, entry->attemptedAt, timing_.reentry))
                    entry->attempted = false;
                entry->present = true;
                return true;
            }

            for (auto& slot : entries_)
                if (!slot.player)
                {
                    slot = Entry{player, true, false, 0};
                    return true;
                }
            return false;
        }

        bool CanAttempt(PlayerKey player, Tick now) const
        {
            if (!timing_.Valid() || !clockSeen_ || now < lastClock_ ||
                (attempted_ && !Elapsed(now, lastAttempt_, timing_.botAttempt)))
                return false;
            for (auto const& slot : entries_)
                if (slot.player == player && player && slot.present)
                    return !slot.attempted;
            return false;
        }

        // Call only after final eligibility and reservation checks, immediately
        // before a normal cast attempt. Rejection/failure does not refund it.
        bool Consume(PlayerKey player, Tick now)
        {
            if (!Advance(now) || !CanAttempt(player, now))
                return false;
            Entry* entry = Find(player);
            entry->attempted = true;
            entry->attemptedAt = now;
            attempted_ = true;
            lastAttempt_ = now;
            return true;
        }

        std::array<PlayerKey, Capacity> TrackedPlayers() const
        {
            std::array<PlayerKey, Capacity> result{};
            for (std::size_t i = 0; i < Capacity; ++i)
                result[i] = entries_[i].player;
            return result;
        }

        bool IsPresent(PlayerKey player) const
        {
            for (auto const& slot : entries_)
                if (player && slot.player == player && slot.present)
                    return true;
            return false;
        }

        std::size_t Size() const
        {
            std::size_t count = 0;
            for (auto const& slot : entries_)
                if (slot.player)
                    ++count;
            return count;
        }

    private:
        bool Advance(Tick now)
        {
            if (!timing_.Valid() || (clockSeen_ && now < lastClock_))
                return false;
            clockSeen_ = true;
            lastClock_ = now;
            return true;
        }

        Entry* Find(PlayerKey player)
        {
            for (auto& slot : entries_)
                if (slot.player == player)
                    return &slot;
            return nullptr;
        }

        void Reclaim(Tick now)
        {
            for (auto& slot : entries_)
                if (slot.player && !slot.present &&
                    (!slot.attempted || Elapsed(now, slot.attemptedAt, timing_.reentry)))
                    slot = {};
        }

        Timing timing_;
        std::array<Entry, Capacity> entries_{};
        bool clockSeen_ = false;
        bool scanned_ = false;
        bool attempted_ = false;
        Tick lastClock_ = 0;
        Tick lastScan_ = 0;
        Tick lastAttempt_ = 0;
    };

    // Conservatively serialize all blessings on a target while a cast is in
    // flight; they may interfere. Other independent families can coexist.
    constexpr Family ReservationBucket(Family family)
    {
        switch (family)
        {
            case Family::Might:
            case Family::Wisdom:
            case Family::Kings:
            case Family::Sanctuary: return Family::Kings;
            case Family::Fortitude:
            case Family::DivineSpirit:
            case Family::ShadowProtection:
            case Family::Mark:
            case Family::Thorns:
            case Family::Intellect: return family;
            default: return Family::None;
        }
    }

    struct Reservation
    {
        PlayerKey target = 0;
        Family bucket = Family::None;
        std::uint64_t serial = 0;

        explicit constexpr operator bool() const { return serial != 0; }
    };

    // One shared coordinator per owning map execution domain, not per bot.
    // Adapter must serialize calls, retain ownership until native cast settles,
    // recheck aura effects and never release based only on elapsed time.
    // No asynchronous pointers, timer callbacks or autonomous spell actions.
    template<std::size_t Capacity = 256>
    class CastReservations
    {
        static_assert(Capacity > 0, "nonempty reservation table");
        struct Entry
        {
            Reservation token{};
            bool settled = false;
            Tick settledAt = 0;
        };

    public:
        explicit constexpr CastReservations(Timing timing = {}) : timing_(timing) {}

        Reservation TryAcquire(PlayerKey target, Family family, Tick now)
        {
            Family const bucket = ReservationBucket(family);
            if (!target || bucket == Family::None || !Advance(now))
                return {};
            Reclaim(now);
            Entry* free = nullptr;
            for (auto& slot : entries_)
            {
                if (slot.token && slot.token.target == target && slot.token.bucket == bucket)
                    return {};
                if (!slot.token && !free)
                    free = &slot;
            }
            if (!free || serial_ == std::numeric_limits<std::uint64_t>::max())
                return {};
            free->token = {target, bucket, ++serial_};
            return free->token;
        }

        bool IsPending(Reservation token) const
        {
            if (!token)
                return false;
            for (auto const& slot : entries_)
                if (slot.token.serial == token.serial && slot.token.target == token.target &&
                    slot.token.bucket == token.bucket && !slot.settled)
                    return true;
            return false;
        }

        // Confirmed success, confirmed failure or confirmed cancellation.
        // An unresolved native cast must remain pending regardless of age.
        // Stale/double completion cannot release a newer reservation.
        bool Settle(Reservation token, Tick now)
        {
            if (!token || !Advance(now))
                return false;
            for (auto& slot : entries_)
                if (slot.token.serial == token.serial &&
                    slot.token.target == token.target && slot.token.bucket == token.bucket &&
                    !slot.settled)
                {
                    slot.settled = true;
                    slot.settledAt = now;
                    return true;
                }
            return false;
        }

        std::size_t Size() const
        {
            std::size_t count = 0;
            for (auto const& slot : entries_)
                if (slot.token)
                    ++count;
            return count;
        }

    private:
        bool Advance(Tick now)
        {
            if (!timing_.Valid() || (clockSeen_ && now < lastClock_))
                return false;
            clockSeen_ = true;
            lastClock_ = now;
            return true;
        }

        void Reclaim(Tick now)
        {
            for (auto& slot : entries_)
                if (slot.token && slot.settled && Elapsed(now, slot.settledAt, timing_.settledHold))
                    slot = {};
        }

        Timing timing_;
        std::array<Entry, Capacity> entries_{};
        bool clockSeen_ = false;
        Tick lastClock_ = 0;
        std::uint64_t serial_ = 0;
    };
}
#endif
