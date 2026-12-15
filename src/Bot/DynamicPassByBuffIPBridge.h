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
#if defined(COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE) && COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE == 1
#include "IndividualProgression.h"
#endif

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
    inline ProgressionFacts ReadVanillaProgression(Player* bot, Player* target,
                                                   bool owningDomainAndConfigSafe)
    {
        ProgressionFacts facts;
#if defined(COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE) && COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE == 1
        static_assert(PROGRESSION_PRE_TBC == FirstTbcStage);
        static_assert(PROGRESSION_TBC_TIER_5 == FirstWrathStage);
        static_assert(PROGRESSION_WOTLK_TIER_5 == LastStage);
        if (!owningDomainAndConfigSafe || !Present(bot) || !Present(target) ||
            bot == target || bot->FindMap() != target->FindMap())
            return facts;
        int const cap = PassByIPConfig.ReadCap();
        if (cap < 0)
            return facts;
        auto const botRaw = sIndividualProgression->GetPlayerProgressionFromQuests(bot);
        auto const targetRaw = sIndividualProgression->GetPlayerProgressionFromQuests(target);
        if (botRaw >= FirstTbcStage || targetRaw >= FirstTbcStage)
            return facts;
        facts.ipEnabled = true;
        facts.cap = cap;
        // Pinned GetEffectiveProgression returns raw for every stage < 13.
        // Restrict both to < 8 before this assignment. No account or legacy
        // paid-expansion config read is necessary for this Vanilla subset.
        facts.botStage = botRaw;
        facts.targetStage = targetRaw;
        facts.botRace = bot->getRace();
        facts.botLevel = bot->GetLevel();
        facts.targetLevel = target->GetLevel();
        facts.verified = PassByIPConfig.ReadCap() == cap;
#else
        (void)bot;
        (void)target;
        (void)owningDomainAndConfigSafe;
#endif
        return facts;
    }
}
#endif
