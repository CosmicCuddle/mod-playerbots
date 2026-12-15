/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_RETIREMENT_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_RETIREMENT_H

#include "DynamicPassByBuffEncounter.h"
#include <memory>

namespace DynamicPassByBuff
{
    constexpr bool SameReservation(Reservation a, Reservation b)
    {
        return a && b && a.serial == b.serial && a.target == b.target &&
            a.bucket == b.bucket;
    }

    // The tracker and reservation table must share one owning execution
    // domain and lifetime. Poll only there. Receipt writers may be native
    // teardown threads; no callback enters Playerbots and no game pointer
    // is stored. Domain teardown must drain or preserve unresolved state.
    template<class Receipt, std::size_t Capacity = 256>
    class RetirementTracker
    {
        struct Entry
        {
            Reservation token{};
            std::shared_ptr<Receipt> receipt{};
        };

    public:
        explicit RetirementTracker(CastReservations<Capacity>& shared) : shared_(shared) {}
        RetirementTracker(RetirementTracker const&) = delete;
        RetirementTracker& operator=(RetirementTracker const&) = delete;

        std::shared_ptr<Receipt> Track(Reservation token)
        {
            if (!shared_.IsPending(token))
                return {};
            Entry* free = nullptr;
            for (auto& entry : entries_)
            {
                if (SameReservation(entry.token, token))
                    return {};
                if (!entry.token && !free)
                    free = &entry;
            }
            if (!free)
                return {};
            auto receipt = std::make_shared<Receipt>();
            free->token = token;
            free->receipt = receipt;
            return receipt;
        }

        // Only the synchronous caller of the exact native dispatch may
        // discard an unclaimed receipt, after proven rejected/not started.
        // Terminal receipts can also be removed here; AttemptOne then
        // settles its reservation. Pending is never discarded.
        bool ForgetResolved(Reservation token, bool rejectedBeforeClaim)
        {
            for (auto& entry : entries_)
            {
                if (!SameReservation(entry.token, token))
                    continue;
                if (entry.receipt->IsTerminal() ||
                    (rejectedBeforeClaim && entry.receipt->Read() == Receipt::State::Fresh))
                {
                    entry = {};
                    return true;
                }
                return false;
            }
            return false;
        }

        std::size_t Poll(Tick now)
        {
            std::size_t settled = 0;
            for (auto& entry : entries_)
            {
                if (!entry.token || !entry.receipt->IsTerminal())
                    continue;
                if (shared_.IsPending(entry.token) && !shared_.Settle(entry.token, now))
                    continue;
                entry = {};
                ++settled;
            }
            return settled;
        }

        std::size_t Size() const
        {
            std::size_t count = 0;
            for (auto const& entry : entries_)
                if (entry.token)
                    ++count;
            return count;
        }

    private:
        CastReservations<Capacity>& shared_;
        std::array<Entry, Capacity> entries_{};
    };
}
#endif
