/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_SCHEDULING_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_SCHEDULING_H

namespace DynamicPassByBuff
{
    // No action injection after a successful ordinary engine action.
    // A false DoNextAction result alone is not proof of safe idleness:
    // failed/queued prerequisites, reactions and route commitments also matter.
    struct IdleTickFacts
    {
        bool requested = false;
        bool compatibleBuild = false;
        bool owningMap = false;
        bool configReadSafe = false;
        bool verifiedAutonomous = false;
        bool nonCombatEngine = false;
        bool fullActivity = false;
        bool ordinaryActionExecuted = true;
        bool noPendingPriorityWork = false;
        bool safeRoute = false;
    };

    constexpr bool CanSchedule(IdleTickFacts const& facts)
    {
        return facts.requested && facts.compatibleBuild && facts.owningMap &&
            facts.configReadSafe && facts.verifiedAutonomous &&
            facts.nonCombatEngine && facts.fullActivity &&
            !facts.ordinaryActionExecuted && facts.noPendingPriorityWork &&
            facts.safeRoute;
    }
}
#endif
