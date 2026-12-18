// Source-only regression cases; not compiled or executed.
#include "../src/Bot/DynamicPassByBuffNearby.h"
#include "../src/Bot/DynamicPassByBuffCoordinator.h"
#include <cassert>
#include <limits>

using namespace DynamicPassByBuff;
struct FakeReceipt
{
    enum class State { Fresh, Pending, Rejected, Retired };
    State state = State::Fresh;
    State Read() const { return state; }
    bool IsTerminal() const { return state == State::Rejected || state == State::Retired; }
};

int main()
{
    // Priming does not open a scan or change the ledger. A rare slot
    // can scan immediately once the pre-existing stagger has elapsed.
    NearbyEncounterState<4> primed;
    assert(!primed.Prime(1000,0));
    assert(primed.Prime(1000,4999));
    assert(!primed.Prime(999,4999));
    assert(!primed.Prime(6000,5000));
    assert(primed.Prime(2000,4999)); // never reset firstSeenAt
    assert(!primed.BeginScan(5998,4999));
    assert(primed.BeginScan(5999,4999));
    assert(!primed.BeginScan(10998,4999)); // scan interval retained
    assert(primed.BeginScan(10999,4999));

    NearbyEncounterState<4> bot;
    NearbySnapshot<4> initial;
    initial.complete = true;
    assert(initial.Add({10,400,true}));
    assert(initial.Add({20,100,true}));
    assert(initial.Add({30,100,false}));
    assert(initial.Add({40,1100,true})); // hysteresis only
    assert(!bot.BeginScan(0,1));
    assert(bot.BeginScan(1,1));
    auto candidates = bot.Apply(initial,1,1);
    assert(candidates[0].key == 20 && candidates[1].key == 10 && !candidates[2].key);
    assert(bot.ledger.Size() == 2);
    assert(bot.ledger.Consume(20,1));
    assert(!bot.Apply(initial,1,1)[0].key); // stale snapshot
    assert(!bot.BeginScan(5000,1));

    NearbySnapshot<4> partial;
    assert(partial.Add({10,100,true}));
    partial.overflow = true;
    assert(bot.BeginScan(5001,1));
    bot.Apply(partial,5001,1);
    assert(bot.ledger.IsPresent(20)); // incomplete never departs
    NearbySnapshot<4> empty;
    empty.complete = true;
    assert(bot.BeginScan(125001,1));
    bot.Apply(empty,125001,2); // map change alone is not absence proof
    assert(bot.ledger.IsPresent(20));
    assert(!bot.ledger.CanAttempt(20,125001));

    NearbySnapshot<4> physical;
    physical.complete = true;
    assert(physical.Add({20,1100,false})); // ineligible but still nearby
    assert(bot.BeginScan(130001,1));
    bot.Apply(physical,130001,2);
    assert(bot.ledger.IsPresent(20));
    assert(!bot.ledger.CanAttempt(20,130001));
    assert(bot.BeginScan(135001,1));
    bot.Apply(empty,135001,2); // trustworthy departure
    assert(!bot.ledger.IsPresent(20));

    NearbySnapshot<4> returned;
    returned.complete = true;
    assert(returned.Add({20,900,true}));
    assert(bot.BeginScan(140001,1));
    auto reentry = bot.Apply(returned,140001,2);
    assert(reentry[0].key == 20 && bot.ledger.CanAttempt(20,140001));
    assert(!bot.BeginScan(145001,2)); // state belongs to one bot
    NearbySnapshot<1> bounded;
    assert(bounded.Add({50,4,true}));
    assert(!bounded.Add({60,5,true}) && bounded.overflow);
    NearbySnapshot<2> duplicate;
    assert(duplicate.Add({50,4,true}));
    assert(!duplicate.Add({50,4,true}) && duplicate.overflow);
    NearbySnapshot<2> invalid;
    assert(!invalid.Add({50,std::numeric_limits<float>::quiet_NaN(),true}));
    assert(invalid.overflow);
    NearbySnapshot<2> outside;
    assert(outside.Add({50,1300,true}) && outside.count == 0);


    // A return into the hysteresis band before cooldown expires counts
    // as re-entry, even if the player is currently ineligible.
    NearbyEncounterState<4> early;
    NearbySnapshot<4> near;
    near.complete = true;
    assert(near.Add({77,100,true}));
    assert(early.BeginScan(0,5000));
    assert(early.Apply(near,0,1)[0].key == 77);
    assert(early.ledger.Consume(77,0));
    assert(early.BeginScan(5000,5000));
    early.Apply(empty,5000,1);
    assert(!early.ledger.IsPresent(77));
    NearbySnapshot<4> band;
    band.complete = true;
    assert(band.Add({77,1100,false}));
    assert(early.BeginScan(10000,5000));
    assert(!early.Apply(band,10000,1)[0].key);
    assert(early.ledger.IsPresent(77));
    assert(!early.ledger.CanAttempt(77,10000));
    assert(early.BeginScan(125000,5000));
    assert(!early.Apply(near,125000,1)[0].key);
    assert(!early.ledger.CanAttempt(77,125000));
    assert(early.BeginScan(130000,5000));
    early.Apply(empty,130000,1);
    assert(!early.ledger.IsPresent(77));
    assert(early.BeginScan(135000,5000));
    assert(early.Apply(near,135000,1)[0].key == 77);
    assert(early.ledger.CanAttempt(77,135000));

    Coordinator<FakeReceipt,2> shared;
    auto cast = shared.TryAcquire(20,Family::Fortitude,0);
    assert(cast);
    auto receipt = shared.Track(cast);
    assert(receipt && shared.PendingReceipts() == 1);
    assert(!shared.Track(cast));
    receipt->state = FakeReceipt::State::Pending;
    shared.Poll();
    assert(!shared.TryAcquire(20,Family::Fortitude,1000000));
    assert(!shared.ForgetResolved(cast,true));
    auto mark = shared.TryAcquire(20,Family::Mark,0);
    assert(mark);
    auto markReceipt = shared.Track(mark);
    assert(markReceipt);
    assert(shared.ForgetResolved(mark,true));
    assert(shared.Settle(mark,0));
    receipt->state = FakeReceipt::State::Retired;
    assert(shared.ForgetResolved(cast,false));
    assert(shared.Settle(cast,0));
    assert(shared.PendingReceipts() == 0);
}
