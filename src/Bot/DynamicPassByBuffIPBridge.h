/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_IP_BRIDGE_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_IP_BRIDGE_H

#include "DynamicPassByBuffNativeFacts.h"
#include "DynamicPassByBuffProgression.h"
#include "DynamicPassByBuffIPConfig.h"
#include "PlayerbotIdentityGeneration.h"

// A pinned, verified static co-build must explicitly enable this bridge.
// Merely finding an IP header is not proof of compatible link/configuration.
// No build-system activation is part of this increment.

namespace DynamicPassByBuff
{
    struct LoginProof
    {
        std::uint64_t botEpoch = 0;
        std::uint64_t humanEpoch = 0;
    };

    // Owning map only; compare with original proofs before each attempt.
    // This is not a substitute for current session, autonomy and route checks.
    inline LoginProof ReadLoginProof(Player const* bot, Player const* target)
    {
        if (!Present(bot) || !Present(target) || bot == target ||
            bot->FindMap() != target->FindMap() ||
            !bot->GetSession()->IsHeadless() || target->GetSession()->IsHeadless())
            return {};
        auto const& identity = PlayerbotIdentityGeneration::Instance();
        return {identity.CurrentPassByRandomBotLogin(bot->GetGUID()),
                identity.CurrentPassByHumanLogin(target->GetGUID())};
    }

    inline bool SameLoginProof(LoginProof const& original, LoginProof const& current)
    {
        return original.botEpoch && original.humanEpoch &&
            original.botEpoch == current.botEpoch &&
            original.humanEpoch == current.humanEpoch;
    }

    // Config and player ownership must be established by caller before this
    // read, including the reload boundary. In the initial Vanilla-only scope
    // GetEffectiveProgression takes its raw-stage fast path (raw < 13),
    // avoiding the later-era account/paid-entitlement classification path.
    // No DB query, quest mutation, forced stage or spell learning.
    ProgressionFacts ReadVanillaProgression(Player* bot, Player* target,
                                             bool owningDomainAndConfigSafe);

    // World config callback only; keep the IP header out of Playerbots AI TUs.
    void PublishNativeIPConfig();
}
#endif
