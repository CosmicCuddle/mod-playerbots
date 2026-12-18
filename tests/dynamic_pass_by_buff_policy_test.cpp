// Standalone policy regression cases; no live Playerbot or Core dependencies.
// Do not compile or dispatch native CI until separately authorised.
#include "../src/Bot/DynamicPassByBuffPolicy.h"
#include <cassert>

using namespace DynamicPassByBuff;

constexpr EncounterFacts allowed{true,true,true,true,true,true,true,true,true,true,true,true};
static_assert(!Eligible({}), "default disabled");
static_assert(Eligible(allowed), "all eligibility facts required");
static_assert(FamilyOf(21564) == Family::Fortitude, "Prayer equivalent");
static_assert(FamilyOf(21850) == Family::Mark, "Gift equivalent");
static_assert(FamilyOf(23028) == Family::Intellect, "Brilliance equivalent");
static_assert(FamilyOf(25916) == Family::Might, "Greater equivalent");
static_assert(FamilyOf(48161) == Family::Fortitude, "future stronger recognised");
static_assert(FamilyOf(0) == Family::None, "unknown spell");
static_assert(Priority(Caster::Mage, Family::Intellect, {}) == 0, "non-mana target");
static_assert(Priority(Caster::Druid, Family::Thorns, {true,true,true,false,false}) == 0, "unsafe thorns");
static_assert(Priority(Caster::Paladin, Family::Sanctuary, {}) == 0, "non-tank");
static_assert(Priority(Caster::Other, Family::Fortitude, {}) == 0, "wrong caster");

int main()
{
    auto good = [](Rank const& r) {
        return CandidateFacts{r.id,true,true,true,true,true,AuraAssessment::MissingAndNonConflicting};
    };
    assert(Choose(allowed, Caster::Priest, {}, good) == 10938);
    assert(Choose(allowed, Caster::Druid, {}, good) == 9885);
    assert(Choose(allowed, Caster::Mage, {}, good) == 0);
    assert(Choose(allowed, Caster::Mage, {true}, good) == 10157);
    assert(Choose(allowed, Caster::Paladin, {false,true}, good) == 25291);
    assert(Choose(allowed, Caster::Paladin, {true}, good) == 25290);
    assert(Choose(allowed, Caster::Paladin, {}, good) == 20217);
    auto denied = allowed;
    denied.progressionAllowed = false;
    assert(Choose(denied, Caster::Priest, {}, good) == 0);
    denied = allowed;
    denied.encounterAttemptAvailable = false;
    assert(Choose(denied, Caster::Priest, {}, good) == 0);
    int evaluations = 0;
    assert(Choose({}, Caster::Priest, {}, [&](Rank const& r) { ++evaluations; return good(r); }) == 0);
    assert(evaluations == 0);
    auto lowLevel = [&](Rank const& r) {
        auto f = good(r);
        if (r.family == Family::Fortitude) f.nativeRank = 1244;
        return f;
    };
    assert(Choose(allowed, Caster::Priest, {}, lowLevel) == 1244);
    auto existing = [&](Rank const& r) {
        auto f = good(r);
        if (r.family == Family::Fortitude) f.aura = AuraAssessment::EqualOrStronger;
        return f;
    };
    assert(Choose(allowed, Caster::Priest, {true}, existing) == 27841);
    auto conflict = [&](Rank const& r) {
        auto f = good(r);
        f.aura = AuraAssessment::Conflict;
        return f;
    };
    assert(Choose(allowed, Caster::Paladin, {true,true,true,true,true}, conflict) == 0);
    auto unknown = [&](Rank const& r) {
        auto f = good(r);
        f.aura = AuraAssessment::Unknown;
        return f;
    };
    assert(Choose(allowed, Caster::Druid, {}, unknown) == 0);
    auto unknownRank = [&](Rank const& r) {
        auto f = good(r);
        f.known = r.id != 10938;
        return f;
    };
    assert(Choose(allowed, Caster::Priest, {}, unknownRank) == 10937);
    auto illegal = [&](Rank const& r) {
        auto f = good(r);
        f.eraLegal = false;
        return f;
    };
    assert(Choose(allowed, Caster::Priest, {}, illegal) == 0);
    auto route = [&](Rank const& r) {
        auto f = good(r);
        f.preservesRouteAndState = false;
        return f;
    };
    assert(Choose(allowed, Caster::Priest, {}, route) == 0);
}
