/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_UPDATE_SCOPE_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_UPDATE_SCOPE_H

#include "DynamicPassByBuffRuntimeGate.h"
#include "SpellDefines.h"

// This explicit integration switch is NOT set in the build system yet.
// A verified pinned co-build and config reload/ownership review are required.
// No native dispatch or per-AI allocation on the ordinary build.
#if defined(COSMIC_DYNAMIC_PASS_BY_BUFF_RUNTIME_VERIFIED) && COSMIC_DYNAMIC_PASS_BY_BUFF_RUNTIME_VERIFIED == 1 && \
    defined(COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE) && COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE == 1 && \
    defined(COSMIC_SPELL_CAST_RETIREMENT_RECEIPT_VERSION) && COSMIC_SPELL_CAST_RETIREMENT_RECEIPT_VERSION == 1
#define COSMIC_DYNAMIC_PASS_BY_BUFF_RUNTIME_AVAILABLE 1
#else
#define COSMIC_DYNAMIC_PASS_BY_BUFF_RUNTIME_AVAILABLE 0
#endif

class Player;

namespace DynamicPassByBuff
{
    // Only the exact Player::Update script path establishes this synchronous
    // scope. It is not a general assertion that every AI call owns a map.
    class ScopedPlayerUpdate
    {
    public:
        explicit ScopedPlayerUpdate(Player const* player) : previous_(current_)
        {
            current_ = player;
        }
        ~ScopedPlayerUpdate() { current_ = previous_; }
        ScopedPlayerUpdate(ScopedPlayerUpdate const&) = delete;
        ScopedPlayerUpdate& operator=(ScopedPlayerUpdate const&) = delete;

        static bool Owns(Player const* player)
        {
            return player && current_ == player;
        }

    private:
        Player const* previous_;
        inline static thread_local Player const* current_ = nullptr;
    };
}
#endif
