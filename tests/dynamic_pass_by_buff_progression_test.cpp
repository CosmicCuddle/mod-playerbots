// Source-only regression assertions, not compiled or executed.
#include "../src/Bot/DynamicPassByBuffProgression.h"
#include <cassert>
using namespace DynamicPassByBuff;
constexpr ProgressionFacts vanilla{true,true,7,7,0,1,60,1};
static_assert(VanillaPairAllowed(vanilla));
static_assert(!VanillaPairAllowed({}));
static_assert(VanillaPairAllowed({true,true,0,7,6,8,60,60}));
static_assert(!VanillaPairAllowed({true,true,7,8,0,1,60,1}));
static_assert(!VanillaPairAllowed({true,true,7,7,8,1,60,1}));
static_assert(!VanillaPairAllowed({true,true,7,0,0,10,60,1}));
static_assert(!VanillaPairAllowed({true,true,7,0,0,11,60,1}));
static_assert(!VanillaPairAllowed({true,true,7,0,0,0,60,1}));
static_assert(!VanillaPairAllowed({true,true,7,0,0,9,60,1}));
static_assert(!VanillaPairAllowed({true,true,3,4,0,1,60,1}));
static_assert(!VanillaPairAllowed({true,true,-1,0,0,1,60,1}));
static_assert(!VanillaPairAllowed({true,true,19,0,0,1,60,1}));
static_assert(!VanillaPairAllowed({true,false,7,0,0,1,60,1}));
static_assert(!VanillaPairAllowed({false,true,7,0,0,1,60,1}));
static_assert(!VanillaPairAllowed({true,true,7,255,0,1,60,1}));
static_assert(!VanillaPairAllowed({true,true,7,0,255,1,60,1}));
static_assert(!VanillaPairAllowed({true,true,7,0,0,1,61,1}));
static_assert(!VanillaPairAllowed({true,true,7,0,0,1,60,61}));
static_assert(!VanillaPairAllowed({true,true,7,0,0,1,0,1}));
static_assert(!VanillaPairAllowed({true,true,7,0,0,1,60,0}));
static_assert(VanillaRankAllowed(vanilla,{Family::Fortitude,10938,60}));
static_assert(!VanillaRankAllowed(vanilla,{Family::Fortitude,48161,80}));
static_assert(!VanillaRankAllowed(vanilla,{Family::Fortitude,21564,60}));
static_assert(!VanillaRankAllowed(vanilla,{Family::Mark,10938,60}));
static_assert(!VanillaRankAllowed(vanilla,{Family::Fortitude,10938,1}));
int main()
{
    auto novice = vanilla;
    novice.botLevel = 12;
    assert(VanillaRankAllowed(novice,{Family::Fortitude,1244,12}));
    assert(!VanillaRankAllowed(novice,{Family::Fortitude,1245,24}));
    // A rank may be legal for the caster but still require target downranking.
    assert(VanillaRankAllowed(vanilla,{Family::Fortitude,10938,60}));
}
