// Source-only idle scheduling contract. Not compiled or executed.
#include "../src/Bot/DynamicPassByBuffScheduling.h"
#include "../src/Bot/DynamicPassByBuffRuntimeGate.h"
#include <cassert>
using namespace DynamicPassByBuff;

constexpr IdleTickFacts idle{true,true,true,true,true,true,true,false,true,true};
static_assert(CanSchedule(idle));
static_assert(!CanSchedule({}));
int main()
{
    auto f = idle;
    f.requested = false;
    assert(!CanSchedule(f));
    f = idle; f.compatibleBuild = false;
    assert(!CanSchedule(f));
    f = idle; f.owningMap = false;
    assert(!CanSchedule(f));
    f = idle; f.configReadSafe = false;
    assert(!CanSchedule(f));
    f = idle; f.verifiedAutonomous = false;
    assert(!CanSchedule(f));
    f = idle; f.nonCombatEngine = false;
    assert(!CanSchedule(f));
    f = idle; f.fullActivity = false;
    assert(!CanSchedule(f));
    f = idle; f.ordinaryActionExecuted = true;
    assert(!CanSchedule(f));
    f = idle; f.noPendingPriorityWork = false;
    assert(!CanSchedule(f));
    f = idle; f.safeRoute = false;
    assert(!CanSchedule(f));
    assert(!RequestedAtStartup());
    SetStartupRequest(true);
    assert(RequestedAtStartup());
    SetStartupRequest(false);
    assert(!RequestedAtStartup());
}
