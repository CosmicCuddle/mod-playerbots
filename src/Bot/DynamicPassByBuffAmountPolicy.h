/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_AMOUNT_POLICY_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_AMOUNT_POLICY_H

#include "DynamicPassByBuffAuraPolicy.h"
#include <cmath>
#include <limits>

namespace DynamicPassByBuff
{
    // Read-only arithmetic matching the ordinary ALL_EFFECTS/EFFECTn
    // flat/percent modifier path for positive, deterministic scalar effects.
    // Charged, script-dependent, random and unrecognised effects are excluded
    // by the native evidence supplier, not simulated here.
    struct ScalarModifiers
    {
        std::int64_t flat = 0;
        float multiplier = 1.0f;
        bool verified = true;

        bool Add(bool percent, std::int32_t value)
        {
            // Negative modifiers can interact with native skip-at-zero
            // behavior. Exclude them from this initial verified subset.
            if (!verified || value < 0 || value > 1000000)
                return verified = false;
            if (percent)
                multiplier += static_cast<float>(value) / 100.0f;
            else
                flat += value;
            if (flat < -1000000 || flat > 1000000 ||
                !std::isfinite(multiplier) || multiplier < 0.0f || multiplier > 100.0f)
                return verified = false;
            return true;
        }

        bool Apply(float& amount) const
        {
            if (!verified || !std::isfinite(amount) || amount <= 0.0f)
                return false;
            amount = amount * multiplier + static_cast<float>(flat);
            return std::isfinite(amount) && amount > 0.0f && amount <= 1000000.0f;
        }
    };

    inline bool PredictScalar(std::int32_t basePoints, std::int32_t dieSides,
                              float pointsPerLevel, float pointsPerCombo,
                              ScalarModifiers const& all, ScalarModifiers const& perEffect,
                              std::int64_t& benefit)
    {
        // No RNG, level scaling, combo points or arithmetic overflow.
        if ((dieSides != 0 && dieSides != 1) || pointsPerLevel != 0.0f ||
            pointsPerCombo != 0.0f || basePoints < 0 || basePoints > 1000000)
            return false;
        float amount = static_cast<float>(basePoints + dieSides);
        if (!all.Apply(amount) || !perEffect.Apply(amount))
            return false;
        benefit = static_cast<std::int64_t>(amount);
        return benefit > 0;
    }

    // Thorns may retaliate against subsequent attacks. This only establishes
    // a quiet, non-PvP solo context at the time of casting, not the player's
    // future intentions. Require the separately reviewed context switch.
    struct ReactiveContext
    {
        bool reviewed = false;
        bool neitherInCombat = false;
        bool neitherPvp = false;
        bool neitherDueling = false;
        bool recipientSolo = false;
        bool noCurrentTargetOrCast = false;
        bool noControlledCompanion = false;
    };

    constexpr bool SafeReactiveContext(ReactiveContext const& f)
    {
        return f.reviewed && f.neitherInCombat && f.neitherPvp &&
            f.neitherDueling && f.recipientSolo && f.noCurrentTargetOrCast &&
            f.noControlledCompanion;
    }
}
#endif
