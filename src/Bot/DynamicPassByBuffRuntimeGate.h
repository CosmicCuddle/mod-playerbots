/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_RUNTIME_GATE_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_RUNTIME_GATE_H

#include <atomic>

namespace DynamicPassByBuff
{
    // The config is a request, not authority to activate an incomplete
    // runtime. Restart-only until the reload/domain contract is reviewed.
    inline std::atomic<bool> StartupRequested{false};

    inline void SetStartupRequest(bool requested)
    {
        StartupRequested.store(requested, std::memory_order_release);
    }

    inline bool RequestedAtStartup()
    {
        return StartupRequested.load(std::memory_order_acquire);
    }
}
#endif
