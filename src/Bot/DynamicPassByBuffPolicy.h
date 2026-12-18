/*
 * This file is part of the mod-playerbots module for AzerothCore.
 * Distributed under the GNU General Public License v2 or (at your option) later.
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_POLICY_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_POLICY_H

#include <array>
#include <cstdint>

namespace DynamicPassByBuff
{
    // Pure policy only. All facts must be supplied by a verified runtime adapter.
    // No engine registration, configuration activation, casting or player lookup here.
    enum class Family : std::uint8_t
    {
        None, Fortitude, DivineSpirit, ShadowProtection, Mark, Thorns,
        Intellect, Might, Wisdom, Kings, Sanctuary
    };

    enum class Caster : std::uint8_t { Other, Priest, Druid, Mage, Paladin };

    struct Rank
    {
        Family family;
        std::uint32_t id;
        std::uint8_t spellLevel; // DBC level, not proof of legal trainer/era access
    };

    // Owner DBC snapshot 2026-12-04. Only ordinary single-target Vanilla
    // player spell IDs are cast candidates. Future-era and group buffs are
    // recognised separately; they are never chosen by this initial catalogue.
    inline constexpr std::array<Rank, 46> VanillaRanks = {{
        {Family::Fortitude, 1243, 1}, {Family::Fortitude, 1244, 12},
        {Family::Fortitude, 1245, 24}, {Family::Fortitude, 2791, 36},
        {Family::Fortitude, 10937, 48}, {Family::Fortitude, 10938, 60},
        {Family::DivineSpirit, 14752, 30}, {Family::DivineSpirit, 14818, 40},
        {Family::DivineSpirit, 14819, 50}, {Family::DivineSpirit, 27841, 60},
        {Family::ShadowProtection, 976, 30}, {Family::ShadowProtection, 10957, 42},
        {Family::ShadowProtection, 10958, 56},
        {Family::Mark, 1126, 1}, {Family::Mark, 5232, 10},
        {Family::Mark, 6756, 20}, {Family::Mark, 5234, 30},
        {Family::Mark, 8907, 40}, {Family::Mark, 9884, 50}, {Family::Mark, 9885, 60},
        {Family::Thorns, 467, 6}, {Family::Thorns, 782, 14}, {Family::Thorns, 1075, 24},
        {Family::Thorns, 8914, 34}, {Family::Thorns, 9756, 44}, {Family::Thorns, 9910, 54},
        {Family::Intellect, 1459, 1}, {Family::Intellect, 1460, 14},
        {Family::Intellect, 1461, 28}, {Family::Intellect, 10156, 42}, {Family::Intellect, 10157, 56},
        {Family::Might, 19740, 4}, {Family::Might, 19834, 12}, {Family::Might, 19835, 22},
        {Family::Might, 19836, 32}, {Family::Might, 19837, 42},
        {Family::Might, 19838, 52}, {Family::Might, 25291, 60},
        {Family::Wisdom, 19742, 14}, {Family::Wisdom, 19850, 24}, {Family::Wisdom, 19852, 34},
        {Family::Wisdom, 19853, 44}, {Family::Wisdom, 19854, 54}, {Family::Wisdom, 25290, 60},
        {Family::Kings, 20217, 20}, {Family::Sanctuary, 20911, 30}
    }};

    struct AuraId { Family family; std::uint32_t id; };
    // Recognition hints, not a complete stacking oracle. Runtime must also
    // inspect actual effects, talents, spell groups and unknown custom auras.
    inline constexpr AuraId OtherRecognisedAuras[] = {
        {Family::Fortitude, 21562}, {Family::Fortitude, 21564}, {Family::Fortitude, 25389},
        {Family::Fortitude, 25392}, {Family::Fortitude, 48161}, {Family::Fortitude, 48162},
        {Family::DivineSpirit, 27681}, {Family::DivineSpirit, 25312}, {Family::DivineSpirit, 32999},
        {Family::DivineSpirit, 48073}, {Family::DivineSpirit, 48074},
        {Family::ShadowProtection, 27683}, {Family::ShadowProtection, 25433},
        {Family::ShadowProtection, 39374}, {Family::ShadowProtection, 48169}, {Family::ShadowProtection, 48170},
        {Family::Mark, 21849}, {Family::Mark, 21850}, {Family::Mark, 26990},
        {Family::Mark, 26991}, {Family::Mark, 48469}, {Family::Mark, 48470},
        {Family::Thorns, 26992}, {Family::Thorns, 53307},
        {Family::Intellect, 23028}, {Family::Intellect, 27126}, {Family::Intellect, 27127},
        {Family::Intellect, 42995}, {Family::Intellect, 43002},
        {Family::Might, 25782}, {Family::Might, 25916}, {Family::Might, 27140},
        {Family::Might, 27141}, {Family::Might, 48931}, {Family::Might, 48932},
        {Family::Might, 48933}, {Family::Might, 48934},
        {Family::Wisdom, 25894}, {Family::Wisdom, 25918}, {Family::Wisdom, 27142},
        {Family::Wisdom, 27143}, {Family::Wisdom, 48935}, {Family::Wisdom, 48936},
        {Family::Wisdom, 48937}, {Family::Wisdom, 48938},
        {Family::Kings, 25898}, {Family::Sanctuary, 25899}
    };

    constexpr Family FamilyOf(std::uint32_t id)
    {
        for (auto const& rank : VanillaRanks)
            if (rank.id == id)
                return rank.family;
        for (auto const& aura : OtherRecognisedAuras)
            if (aura.id == id)
                return aura.family;
        return Family::None;
    }

    struct EncounterFacts
    {
        bool enabled = false;
        bool verifiedAutonomousRandomBot = false;
        bool verifiedHuman = false;
        bool bothPresentAlive = false;
        bool allowedOpenWorld = false;
        bool friendlyAndVisible = false;
        bool outsideSameGroup = false;
        bool safeIdleCastState = false; // combat, mount, form, travel/route guards
        bool progressionAllowed = false; // effective era and F14 checked
        bool pvpAllowed = false;
        bool inRangeAndLineOfSight = false;
        bool encounterAttemptAvailable = false;
    };

    constexpr bool Eligible(EncounterFacts const& f)
    {
        return f.enabled && f.verifiedAutonomousRandomBot && f.verifiedHuman &&
            f.bothPresentAlive && f.allowedOpenWorld && f.friendlyAndVisible &&
            f.outsideSameGroup && f.safeIdleCastState && f.progressionAllowed &&
            f.pvpAllowed && f.inRangeAndLineOfSight && f.encounterAttemptAvailable;
    }

    struct Recipient
    {
        bool usesMana = false; // class/spec resource, not current mana/form
        bool physicalDamage = false;
        bool meleeOrTank = false;
        bool tank = false;
        bool thornsSafe = false; // positive contextual evidence, not assumed
    };

    // Higher priority first; equal/stronger and conflicting buffs are filtered
    // separately. Unknown hybrid role: pass conservative false role facts.
    constexpr int Priority(Caster caster, Family family, Recipient const& r)
    {
        switch (caster)
        {
            case Caster::Priest:
                if (family == Family::Fortitude) return 30;
                if (family == Family::DivineSpirit && r.usesMana) return 20;
                if (family == Family::ShadowProtection) return 10;
                break;
            case Caster::Druid:
                if (family == Family::Mark) return 30;
                if (family == Family::Thorns && r.meleeOrTank && r.thornsSafe) return 20;
                break;
            case Caster::Mage:
                if (family == Family::Intellect && r.usesMana) return 30;
                break;
            case Caster::Paladin:
                if (family == Family::Might && r.physicalDamage) return 40;
                if (family == Family::Wisdom && r.usesMana) return 30;
                if (family == Family::Kings) return 20;
                if (family == Family::Sanctuary && r.tank) return 10;
                break;
            default: break;
        }
        return 0;
    }

    enum class AuraAssessment : std::uint8_t
    {
        Unknown, MissingAndNonConflicting, SafeStrictUpgrade, EqualOrStronger, Conflict
    };

    struct CandidateFacts
    {
        // Returned native target-appropriate rank must match the candidate ID.
        // The adapter must apply GetAuraRankForLevel and verify known/era/legal.
        std::uint32_t nativeRank = 0;
        bool known = false;
        bool eraLegal = false;
        bool instantSingleTarget = false;
        bool nativeCastAllowed = false;
        bool preservesRouteAndState = false;
        AuraAssessment aura = AuraAssessment::Unknown;
    };

    constexpr bool CanChoose(Rank const& rank, CandidateFacts const& f)
    {
        return f.nativeRank == rank.id && f.known && f.eraLegal &&
            f.instantSingleTarget && f.nativeCastAllowed && f.preservesRouteAndState &&
            (f.aura == AuraAssessment::MissingAndNonConflicting ||
             f.aura == AuraAssessment::SafeStrictUpgrade);
    }

    // Adapter evaluates candidate facts from live state. No spell cast or
    // encounter mutation. Revalidate eligibility and reserve attempt immediately
    // before casting on the owning map thread; failure consumes the encounter.
    template<class Evaluate>
    std::uint32_t Choose(EncounterFacts const& encounter, Caster caster,
                         Recipient const& recipient, Evaluate evaluate)
    {
        if (!Eligible(encounter))
            return 0;
        std::uint32_t chosen = 0;
        int bestPriority = 0;
        std::uint8_t bestLevel = 0;
        for (auto const& rank : VanillaRanks)
        {
            int const priority = Priority(caster, rank.family, recipient);
            if (!priority || priority < bestPriority ||
                (priority == bestPriority && rank.spellLevel <= bestLevel))
                continue;
            if (!CanChoose(rank, evaluate(rank)))
                continue;
            chosen = rank.id;
            bestPriority = priority;
            bestLevel = rank.spellLevel;
        }
        return chosen;
    }
}

#endif
