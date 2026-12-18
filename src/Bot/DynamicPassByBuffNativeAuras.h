/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_AURAS_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_AURAS_H

#include "DynamicPassByBuffAuraPolicy.h"
#include "DynamicPassByBuffNativeFacts.h"
#include "SpellAuras.h"
#include "SpellAuraEffects.h"
#include "DynamicPassByBuffNativeAmounts.h"

namespace DynamicPassByBuff
{
    inline constexpr std::size_t MaxNativeAuraApplications = 256;

    // Positive, explicit single-unit aura only. Reject unknown target layouts
    // rather than guessing. Sanctuary/dummy effects must also pass this gate.
    inline bool IsNativeSingleTargetBuff(SpellInfo const& info)
    {
        if (info.IsPassive() || !info.IsPositive() || info.IsChanneled() ||
            info.IsAutoRepeatRangedSpell() || info.CalcCastTime() != 0 || info.Speed != 0 ||
            info.GetDuration() <= 0 || info.HasAttribute(SPELL_ATTR0_CANCELS_AUTO_ATTACK_COMBAT))
            return false;
        bool hasAura = false;
        for (auto const& effect : info.GetEffects())
        {
            if (!effect.IsEffect())
                continue;
            auto const target = effect.TargetA.GetTarget();
            if (effect.Effect != SPELL_EFFECT_APPLY_AURA || effect.ApplyAuraName == SPELL_AURA_NONE ||
                !info.IsPositiveEffect(effect.EffectIndex) ||
                (target != TARGET_UNIT_TARGET_ALLY && target != TARGET_UNIT_TARGET_ANY) ||
                static_cast<unsigned>(effect.TargetB.GetTarget()) != 0 ||
                effect.IsTargetingArea() || effect.ChainTarget > 1 || effect.TriggerSpell)
                return false;
            hasAura = true;
        }
        return hasAura;
    }

    inline EffectSet ReadAppliedEffects(AuraApplication& application)
    {
        EffectSet set;
        Aura const* aura = application.GetBase();
        if (!aura || !application.IsPositive())
            return set;
        auto const mask = application.GetEffectMask();
        for (std::uint8_t i = 0; i < MAX_SPELL_EFFECTS; ++i)
        {
            if (!(mask & (1u << i)))
                continue;
            AuraEffect const* effect = aura->GetEffect(i);
            if (!application.IsActive(i) || !effect || set.count == set.values.size())
                return {};
            std::int64_t benefit = effect->GetAmount();
            // Only scalar, positive benefit effects with understood semantics.
            // Script/dummy effects (e.g. Sanctuary) are deliberately unknown.
            switch (effect->GetAuraType())
            {
                case SPELL_AURA_MOD_RESISTANCE:
                case SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE:
                case SPELL_AURA_MOD_STAT:
                case SPELL_AURA_MOD_TOTAL_STAT_PERCENTAGE:
                case SPELL_AURA_MOD_ATTACK_POWER:
                case SPELL_AURA_MOD_RANGED_ATTACK_POWER:
                case SPELL_AURA_MOD_POWER_REGEN:
                case SPELL_AURA_DAMAGE_SHIELD:
                    break;
                case SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN:
                    benefit = -benefit;
                    break;
                default:
                    return {};
            }
            set.values[set.count++] = {static_cast<std::uint32_t>(effect->GetAuraType()),
                effect->GetMiscValue(), effect->GetMiscValueB(), benefit, true};
        }
        set.complete = true;
        return set;
    }

    // Unknown active beneficial aura with overlapping effect category is
    // conservatively protected. Native group/specific/rank rules are checked
    // for all auras including passive auras. Known independent buff families
    // are not rejected merely because both improve attributes.
    inline bool OverlapsUnknownEffect(SpellInfo const& candidate, AuraApplication const& app)
    {
        Aura const* aura = app.GetBase();
        if (!aura || !app.IsPositive() || aura->GetSpellInfo()->IsPassive())
            return false;
        for (auto const& proposed : candidate.GetEffects())
        {
            if (!proposed.IsEffect())
                continue;
            for (std::uint8_t i = 0; i < MAX_SPELL_EFFECTS; ++i)
            {
                if (!(app.GetEffectMask() & (1u << i)))
                    continue;
                AuraEffect const* effect = aura->GetEffect(i);
                if (effect && effect->GetAuraType() == proposed.ApplyAuraName)
                    return true;
            }
        }
        return false;
    }

    // Sanctuary's primary dummy aura (20911) invokes the native paladin
    // script, which casts the hidden strength/stamina aura (67480).
    // Validate the loaded binding and companion shape; do not simulate
    // the application or add a triggered cast here. Unexpected custom
    // links/scripts or an ambiguous overlap deny this optional buff.
    inline SpellInfo const* ReadSanctuaryCompanion(SpellInfo const& candidate)
    {
        if (candidate.Id != 20911)
            return nullptr;
        auto const bounds = sObjectMgr->GetSpellScriptsBounds(candidate.Id);
        auto script = bounds.first;
        if (script == bounds.second ||
            sObjectMgr->GetScriptName(script->second) != "spell_pal_blessing_of_sanctuary" ||
            ++script != bounds.second)
            return nullptr;
        auto const id = static_cast<int32>(candidate.Id);
        for (int32 offset : {int32(SPELL_LINK_CAST), int32(SPELL_LINK_HIT), int32(SPELL_LINK_AURA)})
            if (sSpellMgr->GetSpellLinked(id + offset) ||
                sSpellMgr->GetSpellLinked(-id - offset))
                return nullptr;

        auto const* companion = sSpellMgr->GetSpellInfo(67480);
        if (!companion || !companion->IsPositive() || companion->IsSingleTarget() ||
            HasNativeBuffScriptsOrLinks(*companion))
            return nullptr;
        bool strength = false;
        bool stamina = false;
        for (auto const& effect : companion->GetEffects())
        {
            if (!effect.IsEffect())
                continue;
            if (effect.Effect != SPELL_EFFECT_APPLY_AURA ||
                effect.ApplyAuraName != SPELL_AURA_MOD_TOTAL_STAT_PERCENTAGE ||
                !companion->IsPositiveEffect(effect.EffectIndex) ||
                effect.TargetA.GetTarget() != TARGET_UNIT_TARGET_ALLY ||
                static_cast<unsigned>(effect.TargetB.GetTarget()) != 0 ||
                effect.IsTargetingArea() || effect.ChainTarget > 1 ||
                effect.TriggerSpell || effect.Amplitude)
                return nullptr;
            if (effect.MiscValue == 0 && !strength)
                strength = true;
            else if (effect.MiscValue == 2 && !stamina)
                stamina = true;
            else
                return nullptr;
        }
        return strength && stamina ? companion : nullptr;
    }

    // Use the same native exclusivity rules for both the primary buff
    // and its known companion. Unknown overlaps are handled separately.
    inline bool NativeBuffExclusive(SpellInfo const& candidate, SpellInfo const* existing,
                                    bool sameCaster)
    {
        bool const exclusive = candidate.IsAuraExclusiveBySpecificWith(existing) ||
            existing->IsAuraExclusiveBySpecificWith(&candidate) ||
            (sameCaster && (candidate.IsAuraExclusiveBySpecificPerCasterWith(existing) ||
                existing->IsAuraExclusiveBySpecificPerCasterWith(&candidate)));
        auto const stack = sSpellMgr->CheckSpellGroupStackRules(&candidate, existing);
        return exclusive || stack == SPELL_GROUP_STACK_RULE_EXCLUSIVE ||
            stack == SPELL_GROUP_STACK_RULE_EXCLUSIVE_HIGHEST ||
            stack == SPELL_GROUP_STACK_RULE_EXCLUSIVE_SAME_EFFECT ||
            (stack == SPELL_GROUP_STACK_RULE_EXCLUSIVE_FROM_SAME_CASTER && sameCaster);
    }

    // Candidate effects are optional positive evidence from a future proven
    // native amount evaluator. Default empty => never guess a same-family
    // upgrade based on base points. The caller must establish the exact
    // replacement contract for every affected application before enabling it.
    inline AuraAssessment ReadNativeAuraAssessment(Player const& bot, Player const& target,
                                                    SpellInfo const& candidate,
                                                    EffectSet const& predicted = {},
                                                    bool replacementProven = false)
    {
        Family const family = FamilyOf(candidate.Id);
        if (family == Family::None || !IsNativeSingleTargetBuff(candidate) ||
            target.GetAppliedAuras().size() > MaxNativeAuraApplications)
            return AuraAssessment::Unknown;
        // Owned but unapplied auras can participate in native stacking.
        // Do not authorize a cast if that hidden state is not accounted for.
        if (target.GetOwnedAuras().size() > MaxNativeAuraApplications)
            return AuraAssessment::Unknown;
        for (auto const& item : target.GetOwnedAuras())
            if (!item.second || !item.second->GetApplicationOfTarget(target.GetGUID()))
                return AuraAssessment::Unknown;
        if (candidate.IsSingleTarget())
            return AuraAssessment::Unknown;
        SpellInfo const* companion = nullptr;
        if (family == Family::Sanctuary)
        {
            companion = ReadSanctuaryCompanion(candidate);
            if (!companion)
                return AuraAssessment::Unknown;
        }
        AuraAssessment result = AuraAssessment::MissingAndNonConflicting;
        unsigned sameFamilyCount = 0;
        for (auto const& item : target.GetAppliedAuras())
        {
            AuraApplication* app = item.second;
            if (!app || !app->GetBase() || !app->GetBase()->GetSpellInfo())
                return AuraAssessment::Unknown;
            Aura const* aura = app->GetBase();
            SpellInfo const* existing = aura->GetSpellInfo();
            Family const other = FamilyOf(existing->Id);
            bool const sameCaster = aura->GetCasterGUID() == bot.GetGUID();

            // An orphan companion is not evidence that a second Sanctuary
            // is safe. Kings/companion overlaps require native stack proof.
            if (((companion || family == Family::Kings) && existing->Id == 67480) ||
                (family == Family::Kings && other == Family::Sanctuary))
                return AuraAssessment::Conflict;
            if (companion && (other == Family::Kings ||
                NativeBuffExclusive(*companion, existing, sameCaster) ||
                OverlapsUnknownEffect(*companion, *app)))
                return AuraAssessment::Conflict;

            if (other == family || candidate.IsRankOf(existing))
            {
                // Multiple existing applications or a non-equivalent rank
                // chain require stronger native replacement evidence.
                if (++sameFamilyCount > 1)
                    return AuraAssessment::Unknown;
                bool existingVanilla = false;
                for (auto const& rank : VanillaRanks)
                    if (rank.id == existing->Id && rank.family == family)
                    {
                        existingVanilla = true;
                        break;
                    }
                result = CombineAuraAssessment(result, CompareSameFamily(predicted,
                    ReadAppliedEffects(*app), candidate.GetDuration(), aura->GetDuration(),
                    replacementProven && other == family && existingVanilla &&
                        IsNativeSingleTargetBuff(*existing) &&
                        candidate.SpellFamilyName == existing->SpellFamilyName &&
                        ProvenSimpleReplacement(bot, target, candidate, *aura),
                    candidate.Id, existing->Id));
                continue;
            }

            if (NativeBuffExclusive(candidate, existing, sameCaster) ||
                (IsBlessing(family) && IsBlessing(other) && sameCaster))
                return AuraAssessment::Conflict;
            if (other == Family::None && OverlapsUnknownEffect(candidate, *app))
                result = CombineAuraAssessment(result, AuraAssessment::Unknown);
        }
        return result;
    }
}
#endif
