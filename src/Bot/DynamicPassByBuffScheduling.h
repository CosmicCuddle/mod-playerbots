/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_SCHEDULING_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_SCHEDULING_H

#include <string_view>

namespace DynamicPassByBuff
{
    // Only an empty queue or a reviewed routine action at its normal
    // relevance may yield one tick. Never elevate over an unknown action,
    // a prerequisite continuation, or a boosted priority.
    constexpr bool IsRoutinePassBySlot(std::string_view name, float relevance,
                                        bool prerequisiteContinuation)
    {
        if (prerequisiteContinuation || !(relevance >= 0.0f))
            return false;
        if (name.empty())
            return relevance == 0.0f;
        if (name == "new rpg status update")
            return relevance <= 11.0f;
        if (name == "choose travel target")
            return relevance <= 6.0f;
        if (name == "choose rpg target" || name == "move to rpg target")
            return relevance <= 5.0f;
        if (name == "new rpg wander random" || name == "new rpg wander npc" ||
            name == "new rpg go camp" || name == "new rpg go grind")
            return relevance <= 3.0f;
        if (name == "move random" || name == "rpg stay" || name == "rpg work" ||
            name == "rpg emote")
            return relevance <= 1.101f;
        if (name == "rpg" || name == "travel" || name == "move to travel target")
            return relevance <= 1.0f;
        return false;
    }

    // Permit one offer per tick, after the normal queue has discarded
    // unusable work, never after any ordinary execution attempt or after
    // initiating a prerequisite chain. A failed Execute can have effects.
    struct RoutineArbitration
    {
        bool offered = false;
        bool ordinaryStarted = false;
        bool prerequisitesQueued = false;

        constexpr bool CanConsider() const
        {
            return !offered && !ordinaryStarted && !prerequisitesQueued;
        }

        constexpr bool TakeOffer(bool routine)
        {
            if (!routine || !CanConsider())
                return false;
            offered = true;
            return true;
        }
    };

    // No action injection after a successful ordinary engine action.
    // A false DoNextAction result alone is not proof of safe idleness:
    // queued prerequisites, reactions and route commitments also matter.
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
