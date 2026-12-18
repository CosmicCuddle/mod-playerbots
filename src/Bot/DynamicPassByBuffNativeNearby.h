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
                if (!player->IsInWorld() || player->IsDuringRemoveFromWorld() ||
                    player->IsBeingTeleported() || player->HasDelayedTeleport() ||
                    player->FindMap() != bot_.FindMap())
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
                // Borrow only within this owning-map synchronous scan;
                // never return/store these pointers in the per-AI ledger.
                observed_[snapshot.count - 1] = player;
            }
        }

        template<class T> void Visit(GridRefMgr<T>&) {}

        Player* Resolve(PlayerKey key) const
        {
            for (std::size_t i = 0; i < snapshot.count; ++i)
                if (snapshot.players[i].key == key)
                    return observed_[i];
            return nullptr;
        }

        NearbySnapshot<> snapshot{};

    private:
        Player& bot_;
        std::size_t visited_ = 0;
        std::array<Player*, NearbyVisitBudget> observed_{};
    };

    // Visit the exact rectangular cell area on this pinned Core, without
    // loading grids. Bound work even if the cell geometry changes upstream.
    // An unloaded grid or transitional observation invalidates absence proof.
    inline bool CollectNativeNearby(Player* bot, NativeNearbyVisitor& visitor,
                                   bool owningMap, bool coverageProven)
    {
        if (!owningMap || !Present(bot) || bot->HasDelayedTeleport() ||
            !bot->FindMap()->IsWorldMap())
            return false;
        Map* map = bot->FindMap();
        CellCoord const coord(Acore::ComputeCellCoord(bot->GetPositionX(), bot->GetPositionY()));
        if (!coord.IsCoordValid())
            return false;
        CellArea const area = Cell::CalculateCellArea(bot->GetPositionX(),
            bot->GetPositionY(), DepartureRadius);
        if (!area.low_bound.IsCoordValid() || !area.high_bound.IsCoordValid() ||
            area.high_bound.x_coord < area.low_bound.x_coord ||
            area.high_bound.y_coord < area.low_bound.y_coord ||
            area.high_bound.x_coord - area.low_bound.x_coord > 4 ||
            area.high_bound.y_coord - area.low_bound.y_coord > 4)
            return false;
        TypeContainerVisitor<NativeNearbyVisitor, GridTypeMapContainer> notifier(visitor);
        bool allLoaded = true;
        for (uint32 x = area.low_bound.x_coord; x <= area.high_bound.x_coord; ++x)
            for (uint32 y = area.low_bound.y_coord; y <= area.high_bound.y_coord; ++y)
            {
                Cell const cell(CellCoord(x, y));
                if (!map->IsGridLoaded(GridCoord(cell.GridX(), cell.GridY())))
                {
                    allLoaded = false;
                    continue;
                }
                map->Visit(cell, notifier);
                if (visitor.snapshot.overflow)
                    return false; // no further cell traversal after saturation
            }
        visitor.snapshot.complete = coverageProven && allLoaded && Present(bot) &&
            bot->FindMap() == map && !bot->HasDelayedTeleport();
        return Present(bot) && bot->FindMap() == map;
    }

    // Value-only compatibility helper; the runtime uses the local visitor
    // itself so target resolution needs no global registry or second scan.
    inline NearbySnapshot<> ReadNativeNearby(Player* bot, bool owningMap,
                                              bool coverageProven)
    {
        if (!owningMap || !Present(bot))
            return {};
        NativeNearbyVisitor visitor(*bot);
        if (!CollectNativeNearby(bot, visitor, owningMap, coverageProven))
            visitor.snapshot.complete = false;
        return visitor.snapshot;
    }
}
#endif
