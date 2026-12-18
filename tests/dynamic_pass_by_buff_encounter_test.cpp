// Standalone regression cases for encounter and reservation policy.
// Written only; compilation requires separate owner approval.
#include "../src/Bot/DynamicPassByBuffEncounter.h"
#include <cassert>
#include <limits>

using namespace DynamicPassByBuff;
static_assert(Timing{}.Valid(), "default timings");
static_assert(!Timing{0,30000,120000,5000}.Valid(), "reject disabled interval");
static_assert(!Timing{5000,30000,1000,5000}.Valid(), "reentry cannot undercut bot limit");
static_assert(!Elapsed(5,10,1), "clock reversal");
static_assert(Elapsed(120000,0,120000), "inclusive cooldown boundary");
static_assert(ReservationBucket(Family::Might) == ReservationBucket(Family::Kings), "blessing conflict bucket");
static_assert(ReservationBucket(Family::Fortitude) != ReservationBucket(Family::Mark), "independent buffs");

int main()
{
    EncounterLedger<2> bot;
    assert(!bot.CanAttempt(100,0));
    assert(bot.BeginScan(0));
    assert(!bot.BeginScan(4999));
    assert(bot.BeginScan(5000));
    assert(bot.Observe(100,Observation::Present,5000));
    assert(bot.Observe(200,Observation::Present,5000));
    assert(!bot.Observe(300,Observation::Present,5000)); // bounded, no eviction
    assert(bot.Size() == 2);
    assert(!bot.Observe(0,Observation::Present,5000));
    assert(bot.CanAttempt(100,5000));
    assert(bot.Consume(100,5000)); // even a failed native attempt counts
    assert(!bot.Consume(100,5000));
    assert(!bot.Consume(200,34999)); // bot-wide cooldown
    assert(bot.Consume(200,35000));
    assert(!bot.Observe(100,Observation::Unknown,125000));
    assert(!bot.Observe(100,static_cast<Observation>(255),125000));
    assert(!bot.Observe(100,Observation::Unknown,999999)); // no clock mutation on incomplete scan
    assert(!bot.CanAttempt(100,125000)); // lingering, cooldown alone insufficient
    assert(!bot.Observe(300,Observation::Present,125000)); // no eviction
    assert(bot.Observe(100,Observation::ConfirmedDeparted,125000));
    assert(bot.Observe(100,Observation::Present,125000));
    assert(bot.CanAttempt(100,125000));
    assert(bot.Consume(100,125000));
    assert(!bot.Observe(100,Observation::ConfirmedDeparted,124999)); // clock reversal
    assert(bot.Observe(100,Observation::ConfirmedDeparted,130000));
    assert(bot.Observe(100,Observation::Present,140000)); // early return
    assert(!bot.CanAttempt(100,300000)); // must depart again after early return
    assert(bot.Observe(100,Observation::ConfirmedDeparted,300000));
    assert(bot.Observe(100,Observation::Present,300000));
    assert(bot.CanAttempt(100,300000));

    EncounterLedger<1> invalid(Timing{0,30000,120000,5000});
    assert(!invalid.BeginScan(0));
    assert(!invalid.Observe(100,Observation::Present,0));
    assert(!invalid.Consume(100,0));

    EncounterLedger<1> boundary;
    assert(boundary.Observe(7,Observation::Present,0));
    assert(boundary.Consume(7,0));
    assert(boundary.Observe(7,Observation::ConfirmedDeparted,1));
    assert(!boundary.Observe(8,Observation::Present,119999)); // protect cooldown slot
    assert(boundary.Observe(8,Observation::Present,120000));
    assert(boundary.CanAttempt(8,120000));
    assert(boundary.Observe(8,Observation::ConfirmedDeparted,120000));
    assert(boundary.Size() == 0); // unattempted departure frees slot

    CastReservations<2> shared;
    auto priest = shared.TryAcquire(100,Family::Fortitude,0);
    assert(priest);
    assert(!shared.TryAcquire(100,Family::Fortitude,0)); // second priest
    auto druid = shared.TryAcquire(100,Family::Mark,0);
    assert(druid); // unrelated aura can coexist
    assert(shared.Size() == 2);
    assert(!shared.TryAcquire(200,Family::Fortitude,0)); // full, no eviction
    assert(!shared.TryAcquire(100,Family::Fortitude,600000)); // no timeout for pending
    assert(shared.Settle(priest,600000));
    assert(!shared.Settle(priest,600000));
    assert(!shared.TryAcquire(100,Family::Fortitude,604999));
    auto later = shared.TryAcquire(100,Family::Fortitude,605000);
    assert(later && later.serial != priest.serial);
    assert(!shared.Settle(priest,605000)); // stale callback
    assert(!shared.Settle(later,604999)); // backwards time
    assert(shared.Settle(later,605000));
    assert(shared.Settle(druid,605000));
    auto paladin = shared.TryAcquire(100,Family::Might,610000);
    assert(paladin);
    assert(!shared.TryAcquire(100,Family::Wisdom,610000));
    assert(!shared.TryAcquire(100,Family::Kings,610000));
    assert(shared.TryAcquire(200,Family::Wisdom,610000)); // different recipient
    assert(!shared.TryAcquire(0,Family::Mark,610000));
    assert(!shared.TryAcquire(100,Family::None,610000));

    CastReservations<1> invalidReservations(Timing{5000,0,120000,5000});
    assert(!invalidReservations.TryAcquire(100,Family::Mark,0));

    EncounterLedger<1> endOfClock;
    auto const max = std::numeric_limits<Tick>::max();
    assert(endOfClock.Observe(1,Observation::Present,max-1));
    assert(endOfClock.Consume(1,max-1));
    assert(!endOfClock.Consume(1,max));
    assert(!endOfClock.BeginScan(0)); // wrap fails closed
}
