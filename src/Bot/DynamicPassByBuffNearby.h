/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NEARBY_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NEARBY_H

#include "DynamicPassByBuffEncounter.h"
#include <cmath>

namespace DynamicPassByBuff
{
    inline constexpr float DetectionRadius = 30.0f;
    inline constexpr float DepartureRadius = 35.0f;
    inline constexpr std::size_t NearbyVisitBudget = 128;
    inline constexpr std::size_t NearbyCandidateBudget = 8;

    struct NearbyPlayer
    {
        PlayerKey key = 0;
        float distanceSquared = 0;
        bool verifiedHuman = false;
    };

    // Includes non-human observations for previously tracked characters.
    // Complete is set only by a reliable, owning-map traversal.
    template<std::size_t Capacity = NearbyVisitBudget>
    struct NearbySnapshot
    {
        std::array<NearbyPlayer, Capacity> players{};
        std::size_t count = 0;
        bool complete = false;
        bool overflow = false;

        bool Add(NearbyPlayer player)
        {
            if (!player.key || !std::isfinite(player.distanceSquared) ||
                player.distanceSquared < 0)
            {
                overflow = true;
                return false;
            }
            if (player.distanceSquared > DepartureRadius * DepartureRadius)
                return true;
            for (std::size_t i = 0; i < count; ++i)
                if (players[i].key == player.key)
                {
                    // Duplicate observations are not trustworthy for absence.
                    overflow = true;
                    return false;
                }
            if (count == Capacity)
            {
                overflow = true;
                return false;
            }
            players[count++] = player;
            return true;
        }
    };

    // One persistent instance per current bot AI, not per scan or map.
    // A map-domain change never resets existing encounters or cooldown.
    // Caller must establish a unique domain identifier and reliable coverage.
    template<std::size_t Encounters = 64>
    class NearbyEncounterState
    {
    public:
        // Start the first-scan stagger when the eligible bot starts its
        // normal AI update, not when a rare scheduling slot finally appears.
        // This does not perform a scan or mutate encounter/cooldown state.
        bool Prime(Tick now, PlayerKey bot)
        {
            if (!bot)
                return false;
            if (!firstSeen_)
            {
                firstSeen_ = true;
                firstSeenAt_ = now;
                botKey_ = bot;
            }
            return bot == botKey_ && now >= firstSeenAt_;
        }

        bool BeginScan(Tick now, PlayerKey bot)
        {
            if (!Prime(now, bot) || !Elapsed(now, firstSeenAt_, bot % DefaultScanInterval) ||
                !ledger.BeginScan(now))
                return false;
            scanOpen_ = true;
            scanAt_ = now;
            return true;
        }

        template<std::size_t Capacity>
        std::array<NearbyPlayer, NearbyCandidateBudget> Apply(
            NearbySnapshot<Capacity> const& scan, Tick now, std::uint64_t domain)
        {
            std::array<NearbyPlayer, NearbyCandidateBudget> result{};
            if (!scanOpen_ || scanAt_ != now)
                return result;
            scanOpen_ = false;
            if (!domain || scan.count > Capacity)
                return result;
            bool valid = true;
            for (std::size_t i = 0; i < scan.count; ++i)
            {
                auto const& p = scan.players[i];
                valid &= p.key && std::isfinite(p.distanceSquared) && p.distanceSquared >= 0 &&
                    p.distanceSquared <= DepartureRadius * DepartureRadius;
                for (std::size_t j = 0; j < i; ++j)
                    valid &= p.key != scan.players[j].key;
            }
            if (!valid)
                return result;
            bool const reliable = scan.complete && !scan.overflow && lastDomain_ == domain;
            lastDomain_ = domain;

            if (reliable)
            {
                for (auto key : ledger.TrackedPlayers())
                {
                    if (!key)
                        continue;
                    bool seen = false;
                    for (std::size_t i = 0; i < scan.count; ++i)
                        seen |= scan.players[i].key == key;
                    if (!seen)
                        ledger.Observe(key, Observation::ConfirmedDeparted, now);
                }
            }

            for (std::size_t i = 0; i < scan.count; ++i)
            {
                auto const& player = scan.players[i];
                // A tracked player remains physically present even in the
                // hysteresis band or after losing recipient eligibility.
                // Early re-entry must not be hidden until cooldown expires.
                bool tracked = false;
                for (auto key : ledger.TrackedPlayers())
                    tracked |= key == player.key;
                bool const candidate = player.verifiedHuman &&
                    player.distanceSquared <= DetectionRadius * DetectionRadius;
                if (!tracked && !candidate)
                    continue;
                if (!ledger.Observe(player.key, Observation::Present, now) ||
                    !candidate ||
                    !ledger.CanAttempt(player.key, now))
                    continue;
                // Deterministic nearest-first shortlist, fixed memory.
                for (auto& slot : result)
                    if (!slot.key || player.distanceSquared < slot.distanceSquared ||
                        (player.distanceSquared == slot.distanceSquared && player.key < slot.key))
                    {
                        // Insert by shifting the remaining entries.
                        auto carry = player;
                        for (auto* p = &slot; p != result.data() + result.size(); ++p)
                        {
                            auto old = *p;
                            *p = carry;
                            carry = old;
                        }
                        break;
                    }
            }
            return result;
        }

        EncounterLedger<Encounters> ledger;

    private:
        bool firstSeen_ = false;
        bool scanOpen_ = false;
        PlayerKey botKey_ = 0;
        Tick firstSeenAt_ = 0;
        Tick scanAt_ = 0;
        std::uint64_t lastDomain_ = 0;
    };
}
#endif
