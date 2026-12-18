// Source-only regression cases. Not compiled or executed before owner approval.
#include "../src/Bot/DynamicPassByBuffAttempt.h"
#include <cassert>

using namespace DynamicPassByBuff;
constexpr EncounterFacts allowed{true,true,true,true,true,true,true,true,true,true,true,true};
constexpr auto ReadAllowed = [] { return allowed; };
constexpr auto Good = [](Rank const& r) {
    return CandidateFacts{r.id,true,true,true,true,true,AuraAssessment::MissingAndNonConflicting};
};
static_assert(FindVanillaRank(10938)->family == Family::Fortitude);
static_assert(FindVanillaRank(21564) == nullptr);
static_assert(FindVanillaRank(48161) == nullptr);

int main()
{
    EncounterLedger<2> priestA, priestB, druid;
    CastReservations<3> map;
    int starts = 0;
    auto pending = [&](std::uint32_t spell, Reservation token) {
        assert(spell && token);
        ++starts;
        return NativeOutcome::PendingOrUnknown;
    };
    assert(priestA.Observe(1,Observation::Present,0));
    assert(priestB.Observe(1,Observation::Present,0));
    assert(druid.Observe(1,Observation::Present,0));
    auto a = AttemptOne(priestA,map,1,0,Caster::Priest,{},ReadAllowed,Good,pending);
    assert(a.status == AttemptStatus::Pending && a.spell == 10938 && a.token);
    assert(starts == 1);
    auto b = AttemptOne(priestB,map,1,0,Caster::Priest,{},ReadAllowed,Good,pending);
    assert(b.status == AttemptStatus::Contended && !b.token);
    assert(starts == 1 && !priestB.CanAttempt(1,120000));
    auto d = AttemptOne(druid,map,1,0,Caster::Druid,{},ReadAllowed,Good,pending);
    assert(d.status == AttemptStatus::Pending && d.spell == 9885 && d.token);
    assert(starts == 2);
    assert(map.Settle(a.token,1));
    assert(map.Settle(d.token,1));
    auto skipped = AttemptOne(priestA,map,1,120000,Caster::Priest,{},ReadAllowed,Good,pending);
    assert(skipped.status == AttemptStatus::Skipped && starts == 2);

    EncounterLedger<2> cancelled;
    CastReservations<2> fresh;
    assert(cancelled.Observe(2,Observation::Present,0));
    int reads = 0;
    auto invalidated = [&] {
        auto f = allowed;
        if (++reads == 2) f.progressionAllowed = false;
        return f;
    };
    auto c = AttemptOne(cancelled,fresh,2,0,Caster::Priest,{},invalidated,Good,pending);
    assert(c.status == AttemptStatus::Cancelled && starts == 2 && reads == 2);
    assert(cancelled.CanAttempt(2,0));
    assert(!fresh.TryAcquire(2,Family::Fortitude,4999));

    EncounterLedger<1> rejected;
    CastReservations<1> rejectedMap;
    assert(rejected.Observe(3,Observation::Present,0));
    auto failure = [&](std::uint32_t,Reservation) {
        ++starts;
        return NativeOutcome::NotStarted;
    };
    auto failed = AttemptOne(rejected,rejectedMap,3,0,Caster::Priest,{},ReadAllowed,Good,failure);
    assert(failed.status == AttemptStatus::Settled && !failed.token && starts == 3);
    assert(!rejected.CanAttempt(3,120000));
    assert(!rejectedMap.TryAcquire(3,Family::Fortitude,4999));
    assert(rejectedMap.TryAcquire(3,Family::Fortitude,5000));

    EncounterLedger<1> off;
    CastReservations<1> offMap;
    assert(off.Observe(4,Observation::Present,0));
    auto disabled = [] { return EncounterFacts{}; };
    auto no = AttemptOne(off,offMap,4,0,Caster::Priest,{},disabled,Good,pending);
    assert(no.status == AttemptStatus::Skipped && starts == 3 && offMap.Size() == 0);

    EncounterLedger<1> freshAura;
    CastReservations<1> auraMap;
    assert(freshAura.Observe(5,Observation::Present,0));
    int snapshots = 0;
    auto read = [&] { ++snapshots; return allowed; };
    auto changed = [&](Rank const& r) {
        auto f = Good(r);
        if (snapshots == 2) f.aura = AuraAssessment::EqualOrStronger;
        return f;
    };
    auto aura = AttemptOne(freshAura,auraMap,5,0,Caster::Priest,{},read,changed,pending);
    assert(aura.status == AttemptStatus::Cancelled && starts == 3);
}
