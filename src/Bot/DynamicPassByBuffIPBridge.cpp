/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#include "DynamicPassByBuffIPBridge.h"

// The two modules define unrelated unscoped GENERAL enumerators. Never
// include IndividualProgression.h in a PlayerbotAI translation unit.
#if defined(COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE) && COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE == 1
#include "IndividualProgression.h"
#endif

namespace DynamicPassByBuff
{
    ProgressionFacts ReadVanillaProgression(Player* bot, Player* target,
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

    void PublishNativeIPConfig()
    {
#if defined(COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE) && COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE == 1
        PassByIPConfig.Publish(sIndividualProgression->enabled,
            sIndividualProgression->progressionLimit);
#else
        PassByIPConfig.Invalidate();
#endif
    }
}
