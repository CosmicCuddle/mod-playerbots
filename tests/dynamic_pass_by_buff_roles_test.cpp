// Source-only role and priority regressions. Not compiled/executed.
#include "../src/Bot/DynamicPassByBuffRoles.h"
#include <cassert>
using namespace DynamicPassByBuff;

constexpr auto warrior = ClassifyRecipient({RecipientClass::Warrior,RoleEvidence::Unknown,false,false});
constexpr auto hunter = ClassifyRecipient({RecipientClass::Hunter,RoleEvidence::Unknown,true,false});
constexpr auto cat = ClassifyRecipient({RecipientClass::Druid,RoleEvidence::Physical,true,false});
constexpr auto bear = ClassifyRecipient({RecipientClass::Druid,RoleEvidence::Tank,true,true});
constexpr auto unknownDruid = ClassifyRecipient({RecipientClass::Druid,RoleEvidence::Unknown,true,false});
constexpr auto holy = ClassifyRecipient({RecipientClass::Paladin,RoleEvidence::CasterOrHealer,true,false});
constexpr auto prot = ClassifyRecipient({RecipientClass::Paladin,RoleEvidence::Tank,true,false});
static_assert(warrior.physicalDamage && warrior.meleeOrTank && !warrior.tank && !warrior.usesMana);
static_assert(hunter.usesMana && hunter.physicalDamage && !hunter.meleeOrTank);
static_assert(cat.physicalDamage && cat.meleeOrTank && !cat.tank && cat.usesMana);
static_assert(bear.tank && bear.physicalDamage && bear.thornsSafe);
static_assert(!unknownDruid.physicalDamage && unknownDruid.usesMana);
static_assert(holy.usesMana && !holy.physicalDamage && !holy.tank);
static_assert(prot.tank && prot.physicalDamage && prot.usesMana);
static_assert(Priority(Caster::Paladin,Family::Might,hunter) > Priority(Caster::Paladin,Family::Wisdom,hunter));
static_assert(Priority(Caster::Mage,Family::Intellect,hunter) > 0);
static_assert(Priority(Caster::Mage,Family::Intellect,warrior) == 0);
static_assert(Priority(Caster::Druid,Family::Thorns,cat) == 0);
static_assert(Priority(Caster::Druid,Family::Thorns,bear) > 0);
static_assert(Priority(Caster::Paladin,Family::Sanctuary,prot) > 0);
static_assert(Priority(Caster::Paladin,Family::Sanctuary,holy) == 0);
static_assert(UniqueTalentTab({0,0,0}) == -1);
static_assert(UniqueTalentTab({10,10,0}) == -1);
static_assert(UniqueTalentTab({0,10,10}) == -1);
static_assert(UniqueTalentTab({9,9,10}) == 2);
static_assert(UniqueTalentTab({10,9,9}) == 0);
static_assert(UniqueTalentTab({0,1,0}) == 1);
int main()
{
    auto shaman = ClassifyRecipient({RecipientClass::Shaman,RoleEvidence::Physical,true,true});
    assert(shaman.physicalDamage && shaman.meleeOrTank && shaman.usesMana && shaman.thornsSafe);
    auto priest = ClassifyRecipient({RecipientClass::Priest,RoleEvidence::Physical,true,true});
    assert(priest.usesMana && !priest.physicalDamage && !priest.thornsSafe);
    auto rogue = ClassifyRecipient({RecipientClass::Rogue,RoleEvidence::Unknown,true,true});
    assert(rogue.physicalDamage && !rogue.usesMana && rogue.thornsSafe);
    auto unknown = ClassifyRecipient({RecipientClass::Unknown,RoleEvidence::Tank,true,true});
    assert(!unknown.usesMana && !unknown.physicalDamage && !unknown.tank && !unknown.thornsSafe);
    auto shamanTank = ClassifyRecipient({RecipientClass::Shaman,RoleEvidence::Tank,true,true});
    assert(!shamanTank.tank && !shamanTank.physicalDamage && !shamanTank.thornsSafe);
    auto noMana = ClassifyRecipient({RecipientClass::Mage,RoleEvidence::CasterOrHealer,false,false});
    assert(!noMana.usesMana);
}
