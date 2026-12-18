/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_ROLES_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_ROLES_H

#include "DynamicPassByBuffPolicy.h"

namespace DynamicPassByBuff
{
    enum class RecipientClass : std::uint8_t
    {
        Unknown, Warrior, Rogue, Hunter, Priest, Mage, Warlock,
        Paladin, Shaman, Druid
    };
    enum class RoleEvidence : std::uint8_t
    {
        Unknown, Physical, Tank, CasterOrHealer
    };

    struct RoleFacts
    {
        RecipientClass characterClass = RecipientClass::Unknown;
        RoleEvidence activeRole = RoleEvidence::Unknown;
        bool manaPool = false;
        // Caller must have positive evidence that reactive damage is safe.
        bool thornsContextSafe = false;
    };

    constexpr Recipient ClassifyRecipient(RoleFacts const& facts)
    {
        Recipient r;
        switch (facts.characterClass)
        {
            case RecipientClass::Warrior:
                r.physicalDamage = true;
                r.meleeOrTank = true;
                r.tank = facts.activeRole == RoleEvidence::Tank;
                break;
            case RecipientClass::Rogue:
                r.physicalDamage = r.meleeOrTank = true;
                break;
            case RecipientClass::Hunter:
                r.usesMana = facts.manaPool;
                r.physicalDamage = true; // ranged attack power counts
                break;
            case RecipientClass::Priest:
            case RecipientClass::Mage:
            case RecipientClass::Warlock:
                r.usesMana = facts.manaPool;
                break;
            case RecipientClass::Paladin:
            case RecipientClass::Shaman:
            case RecipientClass::Druid:
                r.usesMana = facts.manaPool;
                r.tank = facts.activeRole == RoleEvidence::Tank &&
                    facts.characterClass != RecipientClass::Shaman;
                r.physicalDamage = r.tank || facts.activeRole == RoleEvidence::Physical;
                r.meleeOrTank = r.physicalDamage;
                break;
            default:
                break;
        }
        r.thornsSafe = r.meleeOrTank && facts.thornsContextSafe;
        return r;
    }

    // No points, tied leading tabs or unrecognised data are unknown,
    // not a guessed default specialization.
    constexpr int UniqueTalentTab(std::array<std::uint32_t, 3> const& points)
    {
        int winner = -1;
        std::uint32_t max = 0;
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            if (points[i] > max)
            {
                winner = static_cast<int>(i);
                max = points[i];
            }
            else if (points[i] == max)
                winner = -1;
        }
        return max ? winner : -1;
    }
}
#endif
