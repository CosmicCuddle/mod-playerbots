/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_AMOUNTS_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_AMOUNTS_H

#include "DynamicPassByBuffAmountPolicy.h"
#include "DynamicPassByBuffNativeFacts.h"
#include "ObjectMgr.h"
#include "SpellAuras.h"

namespace DynamicPassByBuff
{
    inline bool HasNativeBuffScriptsOrLinks(SpellInfo const& info)
    {
        auto const bounds = sObjectMgr->GetSpellScriptsBounds(info.Id);
        if (bounds.first != bounds.second)
            return true;
        auto const id = static_cast<int32>(info.Id);
        for (int32 offset : {int32(SPELL_LINK_CAST), int32(SPELL_LINK_HIT), int32(SPELL_LINK_AURA)})
            if (sSpellMgr->GetSpellLinked(id + offset) ||
                sSpellMgr->GetSpellLinked(-id + offset))
                return true;
        return false;
    }

    // Reproduce only the permanent, uncharged scalar modifier subset of
    // Player::ApplySpellMod. Do not call CalcValue/ApplySpellMod, construct
    // an Aura, invoke script amount hooks or consume talent charges.
    inline bool ReadScalarMods(Player const& bot, SpellInfo const& info,
                               SpellModOp op, ScalarModifiers& out)
    {
        auto const& mods = bot.GetSpellModList(op);
        if (mods.size() > 64)
            return false;
        for (SpellModifier const* mod : mods)
        {
            if (!mod || !mod->ownerAura || mod->op != op)
                return false;
            auto const* source = sSpellMgr->GetSpellInfo(mod->spellId);
            if (!source)
                return false;
            // This is the ordinary family-mask path. Global script
            // overrides to spell-mod eligibility must be independently
            // audited before authorizing the upgrade build switch.
            if (!info.IsAffected(source->SpellFamilyName, mod->mask))
                continue;
            if (mod->ownerAura->IsRemoved() || mod->ownerAura->IsUsingCharges() ||
                (mod->type != SPELLMOD_FLAT && mod->type != SPELLMOD_PCT) ||
                !out.Add(mod->type == SPELLMOD_PCT, mod->value))
                return false;
        }
        return true;
    }

    inline EffectSet PreviewNativeScalarBuff(Player const& bot, SpellInfo const& info)
    {
        EffectSet set;
        if (!bot.IsControlledByPlayer() || bot.GetSpellModOwner() != &bot ||
            !info.IsAffectedBySpellMods() || info.IsSingleTarget() ||
            info.IsMultiSlotAura() || info.StackAmount > 1 || info.ProcCharges ||
            info.ProcFlags || info.ManaPerSecond || info.ManaPerSecondPerLevel ||
            info.GetDuration() <= 0 || info.GetDuration() != info.GetMaxDuration() ||
            info.HasAttribute(SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC) ||
            bot.HasAuraTypeWithAffectMask(SPELL_AURA_PERIODIC_HASTE, &info) ||
            GetDiminishingReturnsGroupForSpell(&info, false) != DIMINISHING_NONE ||
            sSpellMgr->GetSpellProcEntry(info.Id) || HasNativeBuffScriptsOrLinks(info))
            return set;

        // Duration hooks and target-specific scripts require positive native
        // evidence. Until the build contract has been verified, this preview
        // must not authorize any replacement. No duration modifiers allowed.
        if (!bot.GetSpellModList(SPELLMOD_DURATION).empty() ||
            !bot.GetSpellModList(SPELLMOD_CHARGES).empty())
            return set;

        ScalarModifiers all;
        if (!ReadScalarMods(bot, info, SPELLMOD_ALL_EFFECTS, all))
            return set;
        constexpr SpellModOp perEffect[] = {SPELLMOD_EFFECT1, SPELLMOD_EFFECT2, SPELLMOD_EFFECT3};
        for (auto const& effect : info.GetEffects())
        {
            if (!effect.IsEffect())
                continue;
            if (effect.Effect != SPELL_EFFECT_APPLY_AURA || effect.Amplitude ||
                effect.TriggerSpell || effect.EffectIndex >= 3 || set.count == set.values.size())
                return {};
            switch (effect.ApplyAuraName)
            {
                case SPELL_AURA_MOD_RESISTANCE:
                case SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE:
                case SPELL_AURA_MOD_STAT:
                case SPELL_AURA_MOD_TOTAL_STAT_PERCENTAGE:
                case SPELL_AURA_MOD_ATTACK_POWER:
                case SPELL_AURA_MOD_RANGED_ATTACK_POWER:
                case SPELL_AURA_MOD_POWER_REGEN:
                    break;
                // No damage-shield target bonus, proc/dummy or reduction
                // effects. Their exact native amount needs further evidence.
                default:
                    return {};
            }
            ScalarModifiers specific;
            std::int64_t amount = 0;
            if (!ReadScalarMods(bot, info, perEffect[effect.EffectIndex], specific) ||
                !PredictScalar(effect.BasePoints, effect.DieSides, effect.RealPointsPerLevel,
                    effect.PointsPerComboPoint, all, specific, amount))
                return {};
            set.values[set.count++] = {static_cast<std::uint32_t>(effect.ApplyAuraName),
                effect.MiscValue, effect.MiscValueB, amount, true};
        }
        set.complete = true;
        return ValidEffects(set) ? set : EffectSet{};
    }

    // Native same-rank-chain replacement branch, restricted to simple
    // distinct-caster, target-owned non-area applications. Never refresh
    // the caster's own aura or replace greater/group variants by guessing.
    inline bool ProvenSimpleReplacement(Player const& bot, Player const& target,
                                        SpellInfo const& candidate, Aura const& existing)
    {
        auto const* info = existing.GetSpellInfo();
        return info && candidate.IsRankOf(info) &&
            !candidate.IsSingleTarget() && !candidate.IsMultiSlotAura() &&
            !candidate.HasAttribute(SPELL_ATTR3_DOT_STACKING_RULE) &&
            candidate.GetSpellSpecific() != SPELL_SPECIFIC_AURA &&
            existing.GetCasterGUID() != bot.GetGUID() &&
            existing.GetOwner() == &target && !existing.IsArea() &&
            !existing.IsSingleTarget() && !existing.IsRemoved() &&
            !existing.IsUsingCharges() && existing.GetStackAmount() == 1 &&
            !existing.GetCastItemGUID() && !info->IsPassive() &&
            !info->IsChanneled() && !HasNativeBuffScriptsOrLinks(*info);
    }
}
#endif
