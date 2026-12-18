/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_PROGRESSION_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_PROGRESSION_H

#include "DynamicPassByBuffPolicy.h"

namespace DynamicPassByBuff
{
    inline constexpr std::uint8_t FirstTbcStage = 8;
    inline constexpr std::uint8_t FirstWrathStage = 13;
    inline constexpr std::uint8_t LastStage = 18;

    struct ProgressionFacts
    {
        bool verified = false;
        bool ipEnabled = false;
        std::int32_t cap = -1;
        std::uint8_t botStage = 255;
        std::uint8_t targetStage = 255;
        std::uint8_t botRace = 0;
        std::uint8_t botLevel = 0;
        std::uint8_t targetLevel = 0;
    };

    constexpr bool VanillaPairAllowed(ProgressionFacts const& p)
    {
        // Do not clamp a later-era character into Vanilla. A zero cap is
        // unlimited in IP, not stage zero. Initial runtime is Vanilla-only;
        // later era support requires additional catalogue and policy review.
        return p.verified && p.ipEnabled &&
            p.cap >= 0 && p.cap <= LastStage &&
            p.botStage < FirstTbcStage && p.targetStage < FirstTbcStage &&
            (!p.cap || (p.botStage <= p.cap && p.targetStage <= p.cap)) &&
            p.botRace >= 1 && p.botRace <= 8 &&
            p.botLevel >= 1 && p.botLevel <= 60 &&
            p.targetLevel >= 1 && p.targetLevel <= 60;
    }

    // The source catalogue is an allowlist, not a trainer grant. Learned
    // spell, native rank, target/effects and any additional gate must still
    // be verified by the native evaluator. No later-era or group cast IDs.
    constexpr bool VanillaRankAllowed(ProgressionFacts const& p, Rank const& candidate)
    {
        if (!VanillaPairAllowed(p) || candidate.spellLevel > p.botLevel)
            return false;
        for (auto const& rank : VanillaRanks)
            if (rank.id == candidate.id && rank.family == candidate.family &&
                rank.spellLevel == candidate.spellLevel)
                return true;
        return false;
    }
}
#endif
