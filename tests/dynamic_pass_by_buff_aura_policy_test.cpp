// Source-only tests, not compiled or executed.
#include "../src/Bot/DynamicPassByBuffAuraPolicy.h"
#include <cassert>

using namespace DynamicPassByBuff;
constexpr EffectSet One(std::int64_t amount)
{
    EffectSet set;
    set.values[0] = {29,2,0,amount,true};
    set.count = 1;
    set.complete = true;
    return set;
}
constexpr EffectSet Mark(std::int64_t armor, std::int64_t stats, std::int64_t resist)
{
    EffectSet set;
    set.values[0] = {22,1,0,armor,true};
    set.values[1] = {29,-1,0,stats,true};
    set.values[2] = {143,126,0,resist,true};
    set.count = 3;
    set.complete = true;
    return set;
}
static_assert(ValidEffects(One(54)));
static_assert(!ValidEffects({}));
static_assert(!ValidEffects(One(0)));
static_assert(!ValidEffects(One(-1)));
static_assert(CompareSameFamily(One(54),One(54),1800000,1000,true) == AuraAssessment::EqualOrStronger);
static_assert(CompareSameFamily(One(54),One(70),1800000,1000,true) == AuraAssessment::EqualOrStronger);
static_assert(CompareSameFamily(One(70),One(54),1800000,1000,true) == AuraAssessment::SafeStrictUpgrade);
static_assert(CompareSameFamily(One(70),One(54),1800000,1000,false) == AuraAssessment::Conflict);
static_assert(CompareSameFamily(One(70),One(54),1000,2000,true) == AuraAssessment::Conflict);
static_assert(CompareSameFamily(One(70),One(54),1000,-1,true) == AuraAssessment::Conflict);
static_assert(CompareSameFamily({},One(54),1000,500,true) == AuraAssessment::Unknown);
static_assert(CompareSameFamily(Mark(300,12,20),Mark(280,11,20),1000,500,true) == AuraAssessment::SafeStrictUpgrade);
static_assert(CompareSameFamily(Mark(300,12,18),Mark(280,11,20),1000,500,true) == AuraAssessment::Conflict);
static_assert(CompareSameFamily(Mark(300,12,20),One(54),1000,500,true) == AuraAssessment::Unknown);
static_assert(IsBlessing(Family::Kings));
static_assert(IsBlessing(Family::Might));
static_assert(IsBlessing(Family::Wisdom));
static_assert(IsBlessing(Family::Sanctuary));
static_assert(!IsBlessing(Family::Mark));
static_assert(CombineAuraAssessment(AuraAssessment::SafeStrictUpgrade,AuraAssessment::EqualOrStronger) == AuraAssessment::EqualOrStronger);
static_assert(CombineAuraAssessment(AuraAssessment::SafeStrictUpgrade,AuraAssessment::Unknown) == AuraAssessment::Unknown);
static_assert(CombineAuraAssessment(AuraAssessment::Unknown,AuraAssessment::Conflict) == AuraAssessment::Conflict);
static_assert(CombineAuraAssessment(AuraAssessment::SafeStrictUpgrade,AuraAssessment::MissingAndNonConflicting) == AuraAssessment::SafeStrictUpgrade);
// Mark rank 1 has armor only; rank 2/3 also grant stats; rank 4+ adds resistance.
constexpr EffectSet MarkArmor(std::int64_t armor)
{
    auto set = Mark(armor, 1, 1);
    set.count = 1;
    return set;
}
constexpr EffectSet MarkArmorStats(std::int64_t armor, std::int64_t stats)
{
    auto set = Mark(armor, stats, 1);
    set.count = 2;
    return set;
}
static_assert(VerifiedMarkShape(1126,MarkArmor(25)));
static_assert(VerifiedMarkShape(5232,MarkArmorStats(65,2)));
static_assert(VerifiedMarkShape(5234,Mark(150,6,5)));
static_assert(!VerifiedMarkShape(21849,Mark(150,6,5)));
static_assert(!VerifiedMarkShape(5232,Mark(150,6,5)));
static_assert(CompareSameFamily(MarkArmorStats(65,2),MarkArmor(25),1000,500,true,5232,1126) == AuraAssessment::SafeStrictUpgrade);
static_assert(CompareSameFamily(Mark(150,6,5),MarkArmorStats(105,4),1000,500,true,5234,6756) == AuraAssessment::SafeStrictUpgrade);
static_assert(CompareSameFamily(Mark(150,6,5),MarkArmor(25),1000,500,true,5234,1126) == AuraAssessment::SafeStrictUpgrade);
static_assert(CompareSameFamily(MarkArmorStats(25,2),MarkArmor(25),1000,500,true,5232,1126) == AuraAssessment::SafeStrictUpgrade);
static_assert(CompareSameFamily(MarkArmorStats(24,2),MarkArmor(25),1000,500,true,5232,1126) == AuraAssessment::Conflict);
static_assert(CompareSameFamily(Mark(150,3,5),MarkArmorStats(105,4),1000,500,true,5234,6756) == AuraAssessment::Conflict);
static_assert(CompareSameFamily(Mark(150,6,5),MarkArmorStats(105,4),1000,500,false,5234,6756) == AuraAssessment::Conflict);
static_assert(CompareSameFamily(Mark(150,6,5),MarkArmorStats(105,4),100,500,true,5234,6756) == AuraAssessment::Conflict);
static_assert(CompareSameFamily(MarkArmorStats(65,2),MarkArmor(25),1000,500,true,5232,21849) == AuraAssessment::Unknown);
static_assert(CompareSameFamily(MarkArmorStats(65,2),MarkArmor(25),1000,500,true) == AuraAssessment::Unknown);
static_assert(CompareSameFamily(MarkArmorStats(65,2),Mark(150,6,5),1000,500,true,5232,5234) == AuraAssessment::Unknown);
int main()
{
    auto duplicate = Mark(300,12,20);
    duplicate.values[1] = duplicate.values[0];
    assert(!ValidEffects(duplicate));
    auto incomplete = One(54);
    incomplete.complete = false;
    assert(!ValidEffects(incomplete));
    auto unverified = One(54);
    unverified.values[0].verified = false;
    assert(!ValidEffects(unverified));
    auto changedMisc = One(54);
    changedMisc.values[0].misc = 3;
    assert(CompareSameFamily(One(70),changedMisc,1000,500,true) == AuraAssessment::Unknown);
    auto changedMiscB = One(54);
    changedMiscB.values[0].miscB = 1;
    assert(CompareSameFamily(One(70),changedMiscB,1000,500,true) == AuraAssessment::Unknown);
    auto reordered = Mark(280,11,20);
    auto old = reordered.values[0];
    reordered.values[0] = reordered.values[2];
    reordered.values[2] = old;
    assert(CompareSameFamily(Mark(300,12,20),reordered,1000,500,true) == AuraAssessment::SafeStrictUpgrade);
    auto tooMany = One(54);
    tooMany.count = 4;
    assert(!ValidEffects(tooMany));
}
