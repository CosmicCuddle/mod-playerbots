// Source-only regression checks; no native compilation authorised.
#include "../src/Bot/DynamicPassByBuffIPConfig.h"
#include "../src/Bot/DynamicPassByBuffRoute.h"
#include <cassert>
#include <limits>

using namespace DynamicPassByBuff;
int main()
{
    IPConfigPublication config;
    assert(config.ReadCap() == -1);
    config.Publish(true, 0);
    assert(config.ReadCap() == 0);
    config.Publish(true, 7);
    assert(config.ReadCap() == 7);
    config.Invalidate();
    assert(config.ReadCap() == -1);
    config.Publish(false, 7);
    assert(config.ReadCap() == -1);
    config.Publish(true, 18);
    assert(config.ReadCap() == 18);
    config.Publish(true, 19);
    assert(config.ReadCap() == -1);
    config.Publish(true, -1);
    assert(config.ReadCap() == -1);
    config.Publish(true, 7);
    assert(config.ReadCap() == 7);

    RouteFacts idle{RouteKind::Idle,false,true,false,0,0,0,0};
    RouteFacts point{RouteKind::Point,true,true,true,1,5,10,15};
    assert(SameSafeRoute(idle,idle));
    assert(SameSafeRoute(point,point));
    assert(!SameSafeRoute({},{}));
    assert(!SameSafeRoute(idle,point));
    assert(!SameSafeRoute(point,idle));
    auto changed = point;
    changed.x += 1;
    assert(!SameSafeRoute(point,changed));
    changed = point; changed.y += 1;
    assert(!SameSafeRoute(point,changed));
    changed = point; changed.z += 1;
    assert(!SameSafeRoute(point,changed));
    changed = point; changed.flags = 2;
    assert(!SameSafeRoute(point,changed));
    changed = point; changed.safeState = false;
    assert(!SameSafeRoute(point,changed));
    changed = point; changed.hasDestination = false;
    assert(!SameSafeRoute(point,changed));
    changed = point; changed.moving = false;
    assert(!SameSafeRoute(point,changed));
    changed = point; changed.kind = RouteKind::Unknown;
    assert(!SameSafeRoute(point,changed));
    changed = point; changed.x = std::numeric_limits<float>::infinity();
    assert(!SameSafeRoute(changed,changed));
    changed = point; changed.z = std::numeric_limits<float>::quiet_NaN();
    assert(!SameSafeRoute(changed,changed));
    changed = idle; changed.hasDestination = true;
    assert(!SameSafeRoute(idle,changed));
    changed = idle; changed.moving = true;
    assert(!SameSafeRoute(changed,changed));
}
