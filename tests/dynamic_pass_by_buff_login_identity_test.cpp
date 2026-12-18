// Requires the actual Core ObjectGuid and Playerbots header.
// Source-only native test, not compiled or executed.
#include "../src/Script/WorldThr/PlayerbotIdentityGeneration.h"
#include <cassert>

int main()
{
    auto& identity = PlayerbotIdentityGeneration::Instance();
    using Kind = PlayerbotIdentityGeneration::PassByIdentity;
    auto const guid = ObjectGuid::Create<HighGuid::Player>(123);
    auto const unknown = ObjectGuid::Create<HighGuid::Player>(124);
    auto const bad = ObjectGuid::Empty;
    assert(!identity.CurrentPassByRandomBotLogin(guid));
    assert(!identity.CurrentPassByHumanLogin(guid));
    assert(!identity.IssueLogin(bad, Kind::RandomBot));

    auto const botEpoch = identity.IssueLogin(guid, Kind::RandomBot);
    assert(botEpoch);
    assert(identity.CurrentLogin(guid) == botEpoch);
    assert(identity.CurrentPassByRandomBotLogin(guid) == botEpoch);
    assert(!identity.CurrentPassByHumanLogin(guid));
    identity.RevokePassByHuman(guid);
    assert(identity.CurrentPassByRandomBotLogin(guid) == botEpoch);
    identity.RetireLogin(guid);
    assert(!identity.CurrentLogin(guid));
    assert(!identity.CurrentPassByRandomBotLogin(guid));

    auto const humanEpoch = identity.IssueLogin(guid, Kind::Human);
    assert(humanEpoch && humanEpoch != botEpoch);
    assert(identity.CurrentPassByHumanLogin(guid) == humanEpoch);
    assert(!identity.CurrentPassByRandomBotLogin(guid));
    auto const ammo = identity.CurrentAmmoScope(guid);
    auto const invitation = identity.IssueInvitation(guid);
    identity.RevokePassByHuman(guid);
    assert(!identity.CurrentPassByHumanLogin(guid));
    assert(identity.CurrentLogin(guid) == humanEpoch);
    assert(identity.CurrentAmmoScope(guid) == ammo);
    assert(identity.CurrentInvitation(guid) == invitation);
    identity.RevokePassByHuman(guid);
    assert(!identity.CurrentPassByHumanLogin(guid));

    auto const unknownEpoch = identity.IssueLogin(unknown);
    assert(unknownEpoch && identity.CurrentLogin(unknown) == unknownEpoch);
    assert(!identity.CurrentPassByHumanLogin(unknown));
    assert(!identity.CurrentPassByRandomBotLogin(unknown));
    auto const newEpoch = identity.IssueLogin(guid, Kind::RandomBot);
    assert(newEpoch && newEpoch != humanEpoch);
    assert(identity.CurrentPassByRandomBotLogin(guid) == newEpoch);
    assert(!identity.CurrentPassByHumanLogin(guid));
    identity.RetireLogin(guid);
    identity.RetireLogin(unknown);
    assert(!identity.CurrentPassByRandomBotLogin(guid));
    assert(!identity.CurrentPassByHumanLogin(guid));
}
