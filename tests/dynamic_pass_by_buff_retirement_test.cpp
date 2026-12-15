// Standalone policy tests using a fake native receipt; not compiled or executed.
#include "../src/Bot/DynamicPassByBuffRetirement.h"
#include <cassert>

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
    CastReservations<2> shared;
    RetirementTracker<FakeReceipt,2> tracker(shared);
    assert(!tracker.Track({}));
    auto first = shared.TryAcquire(100,Family::Fortitude,0);
    assert(first && shared.IsPending(first));
    auto receipt = tracker.Track(first);
    assert(receipt && tracker.Size() == 1);
    assert(!tracker.Track(first));
    receipt->state = FakeReceipt::State::Pending;
    assert(!tracker.ForgetResolved(first,true));
    assert(tracker.Poll(100000) == 0); // no expiry for pending
    assert(shared.IsPending(first));
    assert(!shared.TryAcquire(100,Family::Fortitude,100000));
    auto mark = shared.TryAcquire(100,Family::Mark,100000);
    auto markReceipt = tracker.Track(mark);
    assert(markReceipt && tracker.Size() == 2);
    assert(tracker.Poll(100000) == 0); // unclaimed alone is not terminal
    assert(!tracker.ForgetResolved(mark,false));
    assert(tracker.ForgetResolved(mark,true)); // synchronous rejection before claim
    assert(shared.Settle(mark,100000));
    receipt->state = FakeReceipt::State::Retired;
    assert(tracker.Poll(100000) == 1);
    assert(!shared.IsPending(first) && tracker.Size() == 0);
    assert(!shared.TryAcquire(100,Family::Fortitude,104999));
    auto next = shared.TryAcquire(100,Family::Fortitude,105000);
    assert(next && !SameReservation(first,next));
    auto nextReceipt = tracker.Track(next);
    assert(nextReceipt && !tracker.ForgetResolved(first,true));
    nextReceipt->state = FakeReceipt::State::Rejected;
    assert(tracker.ForgetResolved(next,false)); // synchronous terminal proof
    assert(shared.Settle(next,105000));
    assert(tracker.Size() == 0);

    CastReservations<1> other;
    RetirementTracker<FakeReceipt,1> otherTracker(other);
    auto otherToken = other.TryAcquire(200,Family::Might,0);
    auto otherReceipt = otherTracker.Track(otherToken);
    assert(otherReceipt);
    otherReceipt->state = FakeReceipt::State::Retired;
    assert(!other.TryAcquire(300,Family::Mark,100));
    assert(otherTracker.Poll(50) == 0); // backwards clock, retain receipt
    assert(other.IsPending(otherToken));
    assert(otherTracker.Poll(100) == 1);
    assert(!other.IsPending(otherToken));
}
