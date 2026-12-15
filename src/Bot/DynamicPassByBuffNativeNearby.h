/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_NEARBY_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_NATIVE_NEARBY_H

#include "DynamicPassByBuffNearby.h"
#include "DynamicPassByBuffIPBridge.h"
#include "CellImpl.h"
#include "GridNotifiers.h"

namespace DynamicPassByBuff
{
    // Player-only visitor, unlike the ordinary nearest-friendly-units
    // search. Stop iterating player references at the budget; do not
    // allocate lists, load grids or query the global player registry.
    class NativeNearbyVisitor
    {
    public:
        explicit NativeNearbyVisitor(Player& bot) : bot_(bot) {}

        void Visit(PlayerMapType& players)
        {
            if (snapshot.overflow)
                return;
            for (auto itr = players.begin(); itr != players.end(); ++itr)
            {
                if (visited_ == NearbyVisitBudget)
                {
                    snapshot.overflow = true;
                    return;
                }
                ++visited_;
                Player* player = itr->GetSource();
                if (!player)
                {
                    snapshot.overflow = true;
                    return;
                }
                if (player == &bot_)
                    continue;
                if (!player->IsInWorld() || player->FindMap() != bot_.FindMap())
                {
                    // Transitional observations cannot establish absence.
                    snapshot.overflow = true;
                    return;
                }
                float const distance = bot_.GetExactDistSq(*player);
                if (!std::isfinite(distance) || distance < 0)
                {
                    snapshot.overflow = true;
                    return;
                }
                if (distance > DepartureRadius * DepartureRadius)
                    continue;
                // Retain physical presence even for an ineligible or
                // phased player; identity/phase changes are not departure.
                bool const human = Present(player) &&
                    !player->GetSession()->IsHeadless() &&
                    AccountMgr::IsPlayerAccount(player->GetSession()->GetSecurity()) &&
                    PlayerbotIdentityGeneration::Instance().CurrentPassByHumanLogin(player->GetGUID()) != 0;
                if (!snapshot.Add({player->GetGUID().GetRawValue(), distance, human}))
                    return;
            }
        }

        template<class T> void Visit(GridRefMgr<T>&) {}

        NearbySnapshot<> snapshot{};

    private:
        Player& bot_;
        std::size_t visited_ = 0;
    };

    // Requires exclusive current map ownership and reliable grid coverage.
    // The pinned Map::Visit skips unloaded grids instead of loading them.
    // The caller must establish that complete local visitation represents
    // physical presence (including across transfers) before enabling
    // absence-based departure. Until then pass false for coverageProven.
    inline NearbySnapshot<> ReadNativeNearby(Player* bot, bool owningMap,
                                              bool coverageProven)
    {
        if (!owningMap || !Present(bot) || !bot->FindMap()->IsWorldMap())
            return {};
        CellCoord const coord(Acore::ComputeCellCoord(bot->GetPositionX(), bot->GetPositionY()));
        if (!coord.IsCoordValid())
            return {};
        NativeNearbyVisitor visitor(*bot);
        Cell::VisitObjects(bot, visitor, DepartureRadius);
        visitor.snapshot.complete = coverageProven && !visitor.snapshot.overflow &&
            Present(bot);
        return visitor.snapshot;
    }
}
#endif
