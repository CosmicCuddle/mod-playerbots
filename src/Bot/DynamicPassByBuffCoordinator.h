/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_COORDINATOR_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_COORDINATOR_H

#include "DynamicPassByBuffRetirement.h"
#include <atomic>
#include <chrono>
#include <mutex>

namespace DynamicPassByBuff
{
    // Process-lifetime, value-only shared protection. GUIDs and receipts
    // remain valid independently of map/AI lifetimes. Every operation locks
    // only the bounded bookkeeping; never execute game/AI/script code under
    // the lock. Native receipt writers do not enter this coordinator.
    template<class Receipt, std::size_t Capacity = 1024>
    class Coordinator
    {
    public:
        Coordinator() : tracker_(shared_) {}
        Coordinator(Coordinator const&) = delete;
        Coordinator& operator=(Coordinator const&) = delete;

        static Coordinator& Instance()
        {
            static Coordinator instance;
            instanceStarted_.store(true, std::memory_order_release);
            return instance;
        }

        static void PollIfStarted()
        {
            if (instanceStarted_.load(std::memory_order_acquire))
                Instance().Poll();
        }

        Reservation TryAcquire(PlayerKey target, Family family, Tick /*scanTime*/)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Tick const now = Now();
            PollLocked(now);
            return shared_.TryAcquire(target, family, now);
        }

        bool Settle(Reservation token, Tick /*scanTime*/)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return shared_.Settle(token, Now());
        }

        std::shared_ptr<Receipt> Track(Reservation token)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return tracker_.Track(token);
        }

        bool ForgetResolved(Reservation token, bool rejectedBeforeClaim)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return tracker_.ForgetResolved(token, rejectedBeforeClaim);
        }

        // Called independently of feature enablement by future world tick.
        // Bounded and at most once per second, even with many map workers.
        void Poll()
        {
            std::lock_guard<std::mutex> lock(mutex_);
            PollLocked(Now());
        }

        std::size_t PendingReceipts() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return tracker_.Size();
        }

        static Tick Now()
        {
            using namespace std::chrono;
            return static_cast<Tick>(duration_cast<milliseconds>(
                steady_clock::now().time_since_epoch()).count());
        }

    private:
        void PollLocked(Tick now)
        {
            if (polled_ && !Elapsed(now, lastPoll_, 1000))
                return;
            tracker_.Poll(now);
            polled_ = true;
            lastPoll_ = now;
        }

        inline static std::atomic<bool> instanceStarted_{false};
        mutable std::mutex mutex_;
        CastReservations<Capacity> shared_;
        RetirementTracker<Receipt, Capacity> tracker_;
        bool polled_ = false;
        Tick lastPoll_ = 0;
    };
}
#endif
