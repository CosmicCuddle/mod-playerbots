/*
 * Naxxramas pass-by buffing, approved by CosmicCuddle.
 * GPL v2 or (at your option) later.
 */
#ifndef PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_ROUTE_H
#define PLAYERBOTS_DYNAMIC_PASS_BY_BUFF_ROUTE_H

#include <cstdint>
#include <cmath>

namespace DynamicPassByBuff
{
    enum class RouteKind : std::uint8_t { Unknown, Idle, Point };

    struct RouteFacts
    {
        RouteKind kind = RouteKind::Unknown;
        bool moving = false;
        bool safeState = false;
        bool hasDestination = false;
        std::uint32_t flags = 0;
        float x = 0, y = 0, z = 0;
    };

    inline bool SameSafeRoute(RouteFacts const& before, RouteFacts const& after)
    {
        if (!before.safeState || !after.safeState ||
            before.kind != after.kind || before.moving != after.moving ||
            before.flags != after.flags)
            return false;
        if (before.kind == RouteKind::Idle)
            return !before.moving && !before.hasDestination && !after.hasDestination;
        if (before.kind != RouteKind::Point || !before.moving ||
            !before.hasDestination || !after.hasDestination)
            return false;
        // Exact current spline destination, no guess based on route type.
        return std::isfinite(before.x) && std::isfinite(before.y) &&
            std::isfinite(before.z) && before.x == after.x &&
            before.y == after.y && before.z == after.z;
    }
}
#endif
