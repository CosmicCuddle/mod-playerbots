// Source-only deterministic modifier and reactive context regressions.
#include "../src/Bot/DynamicPassByBuffAmountPolicy.h"
#include <cassert>
#include <limits>

using namespace DynamicPassByBuff;
int main()
{
    ScalarModifiers none, all, specific;
    std::int64_t amount = 0;
    assert(PredictScalar(53,1,0,0,none,none,amount) && amount == 54);
    assert(PredictScalar(54,0,0,0,none,none,amount) && amount == 54);
    assert(all.Add(true,30));
    assert(PredictScalar(53,1,0,0,all,none,amount) && amount == 70);
    assert(specific.Add(false,5));
    assert(PredictScalar(53,1,0,0,all,specific,amount) && amount == 75);
    assert(specific.Add(true,20));
    assert(PredictScalar(53,1,0,0,all,specific,amount) && amount == 89);
    assert(!PredictScalar(53,2,0,0,all,specific,amount));
    assert(!PredictScalar(53,-1,0,0,all,specific,amount));
    assert(!PredictScalar(53,1,1,0,all,specific,amount));
    assert(!PredictScalar(53,1,0,1,all,specific,amount));
    assert(!PredictScalar(-1,1,0,0,all,specific,amount));
    assert(!PredictScalar(0,0,0,0,all,specific,amount));
    assert(!PredictScalar(1000001,0,0,0,all,specific,amount));
    assert(!PredictScalar(53,1,std::numeric_limits<float>::quiet_NaN(),0,all,specific,amount));
    ScalarModifiers negative;
    assert(!negative.Add(true,-10));
    assert(!negative.verified);
    assert(!PredictScalar(53,1,0,0,negative,none,amount));
    ScalarModifiers huge;
    assert(!huge.Add(true,1000000));
    ScalarModifiers flat;
    assert(flat.Add(false,1000000));
    assert(!flat.Add(false,1));
    ScalarModifiers twoTalents;
    assert(twoTalents.Add(true,10));
    assert(twoTalents.Add(true,20));
    assert(PredictScalar(100,0,0,0,twoTalents,none,amount) && amount >= 129 && amount <= 130);
    EffectSet weaker, stronger;
    weaker.values[0] = {29,2,0,54,true}; weaker.count = 1; weaker.complete = true;
    stronger = weaker;
    stronger.values[0].benefit = 70;
    assert(CompareSameFamily(stronger,weaker,1800000,120000,true) == AuraAssessment::SafeStrictUpgrade);
    assert(CompareSameFamily(stronger,weaker,1800000,120000,false) == AuraAssessment::Conflict);
    assert(CompareSameFamily(weaker,stronger,1800000,120000,true) == AuraAssessment::EqualOrStronger);
    assert(CompareSameFamily(stronger,weaker,120000,1800000,true) == AuraAssessment::Conflict);

    ReactiveContext safe{true,true,true,true,true,true,true};
    assert(SafeReactiveContext(safe));
    assert(!SafeReactiveContext({}));
    auto unsafe = safe; unsafe.reviewed = false;
    assert(!SafeReactiveContext(unsafe));
    unsafe = safe; unsafe.neitherInCombat = false;
    assert(!SafeReactiveContext(unsafe));
    unsafe = safe; unsafe.neitherPvp = false;
    assert(!SafeReactiveContext(unsafe));
    unsafe = safe; unsafe.neitherDueling = false;
    assert(!SafeReactiveContext(unsafe));
    unsafe = safe; unsafe.recipientSolo = false;
    assert(!SafeReactiveContext(unsafe));
    unsafe = safe; unsafe.noCurrentTargetOrCast = false;
    assert(!SafeReactiveContext(unsafe));
    unsafe = safe; unsafe.noControlledCompanion = false;
    assert(!SafeReactiveContext(unsafe));
}
