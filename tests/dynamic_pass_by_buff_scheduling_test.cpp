// Pure priority-slot and scheduling contract.
#include "../src/Bot/DynamicPassByBuffScheduling.h"
#include "../src/Bot/DynamicPassByBuffRuntimeGate.h"
#include <cassert>
using namespace DynamicPassByBuff;

constexpr IdleTickFacts idle{true,true,true,true,true,true,true,false,true,true};
static_assert(CanSchedule(idle));
static_assert(!CanSchedule({}));
static_assert(IsRoutinePassBySlot("", 0.0f, false));
static_assert(IsRoutinePassBySlot("new rpg status update", 11.0f, false));
static_assert(IsRoutinePassBySlot("new rpg wander npc", 3.0f, false));
static_assert(IsRoutinePassBySlot("move to rpg target", 5.0f, false));
static_assert(IsRoutinePassBySlot("move to travel target", 1.0f, false));
static_assert(IsRoutinePassBySlot("choose travel target", 6.0f, false));
static_assert(!IsRoutinePassBySlot("new rpg status update", 11.01f, false));
static_assert(!IsRoutinePassBySlot("new rpg status update", 11.0f, true));
static_assert(!IsRoutinePassBySlot("new rpg travel flight", 3.0f, false));
static_assert(!IsRoutinePassBySlot("new rpg do quest", 3.0f, false));
static_assert(!IsRoutinePassBySlot("new rpg outdoor pvp", 3.0f, false));
static_assert(!IsRoutinePassBySlot("new rpg do gather", 3.0f, false));
static_assert(!IsRoutinePassBySlot("heal", 1.0f, false));
static_assert(!IsRoutinePassBySlot("attack", 1.0f, false));
static_assert(!IsRoutinePassBySlot("unknown", 0.1f, false));
static_assert(!IsRoutinePassBySlot("travel", -1.0f, false));
static_assert(!IsRoutinePassBySlot("", 1.0f, false));
static_assert(!IsRoutinePassBySlot("move random", 2.0f, false));
constexpr bool TestRoutineArbitration()
{
    RoutineArbitration a;
    if (a.TakeOffer(false) || !a.CanConsider()) return false;
    if (a.TakeOffer(false) || !a.TakeOffer(true)) return false;
    if (a.TakeOffer(true) || a.CanConsider()) return false;

    RoutineArbitration b;
    b.ordinaryStarted = true; // even a failed execution prohibits injection
    if (b.TakeOffer(true)) return false;

    RoutineArbitration c;
    c.prerequisitesQueued = true;
    if (c.TakeOffer(true)) return false;

    RoutineArbitration d;
    if (d.TakeOffer(false) || d.TakeOffer(false)) return false;
    return d.TakeOffer(true); // ordinary engine discarded unusable work
}
static_assert(TestRoutineArbitration());
constexpr BGStrategyNoOpFacts safeBGNoOp{true,true,true,true,true,true,true,true,true};
static_assert(CanDiscardBGStrategyCheck(safeBGNoOp));
static_assert(!CanDiscardBGStrategyCheck({}));
constexpr bool TestBGNoOpGuards()
{
    auto f = safeBGNoOp;
    f.activeArbitration = false;
    if (CanDiscardBGStrategyCheck(f)) return false;
    f = safeBGNoOp; f.exactAction = false;
    if (CanDiscardBGStrategyCheck(f)) return false;
    f = safeBGNoOp; f.outsideBattleground = false;
    if (CanDiscardBGStrategyCheck(f)) return false;
    f = safeBGNoOp; f.noBattlegroundQueue = false;
    if (CanDiscardBGStrategyCheck(f)) return false;
    f = safeBGNoOp; f.noBattlegroundStrategy = false;
    if (CanDiscardBGStrategyCheck(f)) return false;
    f = safeBGNoOp; f.noContinuation = false;
    if (CanDiscardBGStrategyCheck(f)) return false;
    f = safeBGNoOp; f.noListeners = false;
    if (CanDiscardBGStrategyCheck(f)) return false;
    f = safeBGNoOp; f.noDependencies = false;
    if (CanDiscardBGStrategyCheck(f)) return false;
    f = safeBGNoOp; f.noDebug = false;
    return !CanDiscardBGStrategyCheck(f);
}
static_assert(TestBGNoOpGuards());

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
