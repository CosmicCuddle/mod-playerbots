/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_ROLES_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_ROLES_H

#include "DynamicPassByBuffRoles.h"
#include "DynamicPassByBuffNativeFacts.h"
#include "AiFactory.h"
#include "Playerbots.h"

namespace DynamicPassByBuff
{
    inline Caster ReadCasterClass(Player const& player)
    {
        switch (player.getClass())
        {
            case CLASS_PRIEST: return Caster::Priest;
            case CLASS_DRUID: return Caster::Druid;
            case CLASS_MAGE: return Caster::Mage;
            case CLASS_PALADIN: return Caster::Paladin;
            default: return Caster::Other;
        }
    }

    // Current owning-map player only. Use active talent distribution rather
    // than AiFactory's default/tie-breaking specialization guess.
    inline Recipient ReadRecipient(Player* player, bool thornsContextSafe)
    {
        if (!Present(player))
            return {};
        RoleFacts facts;
        facts.manaPool = player->GetMaxPower(POWER_MANA) > 0;
        facts.thornsContextSafe = thornsContextSafe;
        switch (player->getClass())
        {
            case CLASS_WARRIOR: facts.characterClass = RecipientClass::Warrior; break;
            case CLASS_ROGUE: facts.characterClass = RecipientClass::Rogue; break;
            case CLASS_HUNTER: facts.characterClass = RecipientClass::Hunter; break;
            case CLASS_PRIEST: facts.characterClass = RecipientClass::Priest; break;
            case CLASS_MAGE: facts.characterClass = RecipientClass::Mage; break;
            case CLASS_WARLOCK: facts.characterClass = RecipientClass::Warlock; break;
            case CLASS_PALADIN: facts.characterClass = RecipientClass::Paladin; break;
            case CLASS_SHAMAN: facts.characterClass = RecipientClass::Shaman; break;
            case CLASS_DRUID: facts.characterClass = RecipientClass::Druid; break;
            default: return {};
        }
        if (facts.characterClass == RecipientClass::Druid)
        {
            // Active combat form is stronger evidence than a guessed spec.
            // Caster/travel form alone does not prove a melee role.
            switch (player->GetShapeshiftForm())
            {
                case FORM_BEAR:
                case FORM_DIREBEAR: facts.activeRole = RoleEvidence::Tank; break;
                case FORM_CAT: facts.activeRole = RoleEvidence::Physical; break;
                default: break;
            }
        }
        else if (player->GetLevel() >= 10 &&
            (facts.characterClass == RecipientClass::Warrior ||
             facts.characterClass == RecipientClass::Paladin ||
             facts.characterClass == RecipientClass::Shaman))
        {
            // Existing native helper reads active spec talent map, no DB.
            auto const tabs = AiFactory::GetPlayerSpecTabs(player);
            std::array<std::uint32_t,3> points{};
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                auto it = tabs.find(static_cast<std::uint8_t>(i));
                if (it != tabs.end())
                    points[i] = it->second;
            }
            int const tab = UniqueTalentTab(points);
            if (tab >= 0)
            {
                if (facts.characterClass == RecipientClass::Warrior && tab == WARRIOR_TAB_PROTECTION)
                    facts.activeRole = RoleEvidence::Tank;
                else if (facts.characterClass == RecipientClass::Paladin)
                {
                    if (tab == PALADIN_TAB_PROTECTION) facts.activeRole = RoleEvidence::Tank;
                    else if (tab == PALADIN_TAB_RETRIBUTION) facts.activeRole = RoleEvidence::Physical;
                    else if (tab == PALADIN_TAB_HOLY) facts.activeRole = RoleEvidence::CasterOrHealer;
                }
                else if (facts.characterClass == RecipientClass::Shaman)
                {
                    if (tab == SHAMAN_TAB_ENHANCEMENT) facts.activeRole = RoleEvidence::Physical;
                    else facts.activeRole = RoleEvidence::CasterOrHealer;
                }
            }
        }
        // No positive CC-context evidence supplied by current runtime:
        // do not enable Thorns merely because recipient is melee.
        return ClassifyRecipient(facts);
    }
}
#endif
