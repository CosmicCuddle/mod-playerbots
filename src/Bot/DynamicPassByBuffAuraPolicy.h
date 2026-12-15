/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_AURA_POLICY_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_AURA_POLICY_H

#include "DynamicPassByBuffPolicy.h"
#include <cstddef>

namespace DynamicPassByBuff
{
    // Values supplied by a proven native effect evaluator. Magnitudes are
    // normalised so a larger value is more useful, including damage reduction.
    // Never infer them solely from spell rank or DBC base points.
    struct EffectValue
    {
        std::uint32_t type = 0;
        std::int32_t misc = 0;
        std::int32_t miscB = 0;
        std::int64_t benefit = 0;
        bool verified = false;
    };

    struct EffectSet
    {
        std::array<EffectValue, 3> values{};
        std::size_t count = 0;
        bool complete = false;
    };

    constexpr bool SameEffect(EffectValue const& a, EffectValue const& b)
    {
        return a.type == b.type && a.misc == b.misc && a.miscB == b.miscB;
    }

    constexpr bool ValidEffects(EffectSet const& set)
    {
        if (!set.complete || !set.count || set.count > set.values.size())
            return false;
        for (std::size_t i = 0; i < set.count; ++i)
        {
            if (!set.values[i].verified || !set.values[i].type || set.values[i].benefit <= 0)
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (SameEffect(set.values[i], set.values[j]))
                    return false;
        }
        return true;
    }

    // Strict componentwise dominance, not a sum or rank comparison. A
    // refresh, shorter duration, extra/unknown effect or mixed gain/loss
    // cannot be treated as a safe upgrade.
    constexpr AuraAssessment CompareSameFamily(EffectSet const& candidate,
                                                EffectSet const& existing,
                                                std::int32_t candidateDuration,
                                                std::int32_t existingRemaining,
                                                bool replacementProven)
    {
        if (!ValidEffects(candidate) || !ValidEffects(existing) ||
            candidate.count != existing.count)
            return AuraAssessment::Unknown;
        bool stronger = false;
        bool weaker = false;
        for (std::size_t i = 0; i < existing.count; ++i)
        {
            bool found = false;
            for (std::size_t j = 0; j < candidate.count; ++j)
            {
                if (!SameEffect(existing.values[i], candidate.values[j]))
                    continue;
                found = true;
                stronger |= candidate.values[j].benefit > existing.values[i].benefit;
                weaker |= candidate.values[j].benefit < existing.values[i].benefit;
                break;
            }
            if (!found)
                return AuraAssessment::Unknown;
        }
        if (!stronger)
            return AuraAssessment::EqualOrStronger;
        if (weaker || !replacementProven || candidateDuration <= 0 ||
            existingRemaining <= 0 || candidateDuration < existingRemaining)
            return AuraAssessment::Conflict;
        return AuraAssessment::SafeStrictUpgrade;
    }

    constexpr bool IsBlessing(Family family)
    {
        return family == Family::Might || family == Family::Wisdom ||
            family == Family::Kings || family == Family::Sanctuary;
    }

    // Aggregate all existing aura verdicts. Any unknown or conflict blocks.
    // Even one equal/stronger application prevents an unsolicited refresh.
    constexpr AuraAssessment CombineAuraAssessment(AuraAssessment first,
                                                    AuraAssessment second)
    {
        if (first == AuraAssessment::Conflict || second == AuraAssessment::Conflict)
            return AuraAssessment::Conflict;
        if (first == AuraAssessment::Unknown || second == AuraAssessment::Unknown)
            return AuraAssessment::Unknown;
        if (first == AuraAssessment::EqualOrStronger || second == AuraAssessment::EqualOrStronger)
            return AuraAssessment::EqualOrStronger;
        if (first == AuraAssessment::SafeStrictUpgrade || second == AuraAssessment::SafeStrictUpgrade)
            return AuraAssessment::SafeStrictUpgrade;
        return AuraAssessment::MissingAndNonConflicting;
    }
}
#endif
