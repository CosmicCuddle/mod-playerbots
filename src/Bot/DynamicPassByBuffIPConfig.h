/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_IP_CONFIG_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_IP_CONFIG_H

#include "DynamicPassByBuffProgression.h"
#include <atomic>

namespace DynamicPassByBuff
{
    // Publish from the serialized world config hooks only. Map workers
    // never read the legacy IP enabled/progressionLimit fields directly.
    // Zero means unavailable; cap zero means unlimited and is distinct.
    class IPConfigPublication
    {
    public:
        void Invalidate() noexcept
        {
            packed_.store(0, std::memory_order_release);
        }

        void Publish(bool enabled, int cap) noexcept
        {
            packed_.store(enabled && cap >= 0 && cap <= LastStage ?
                static_cast<unsigned>(cap + 1) : 0, std::memory_order_release);
        }

        int ReadCap() const noexcept
        {
            auto const packed = packed_.load(std::memory_order_acquire);
            return packed ? static_cast<int>(packed - 1) : -1;
        }

    private:
        std::atomic<unsigned> packed_{0};
    };

    inline IPConfigPublication PassByIPConfig;
}
#endif
