#include "../../../src/Script/WorldThr/PlayerbotIdentityGeneration.h"
#include <cstdlib>
#include <iostream>

int main()
{
    auto& epochs = PlayerbotIdentityGeneration::Instance();
    ObjectGuid owner{1}, bot{2}, unrelated{3}, invalid{0};
    unsigned checks = 0;
    auto check = [&](bool ok) { if (!ok) std::abort(); ++checks; };
    check(!epochs.IssueLogin(invalid));
    check(!epochs.CurrentAmmoScope(owner));
    epochs.InvalidateAmmoScope(owner);
    check(!epochs.CurrentAmmoScope(owner));
    auto const ownerLogin = epochs.IssueLogin(owner);
    auto const botLogin = epochs.IssueLogin(bot);
    auto const ownerInvitation = epochs.IssueInvitation(owner);
    auto const botInvitation = epochs.IssueInvitation(bot);
    auto const ownerScope = epochs.CurrentAmmoScope(owner);
    auto previous = epochs.CurrentAmmoScope(bot);
    check(ownerLogin && botLogin && ownerScope && previous && ownerScope != previous);
    for (unsigned i = 0; i < 10000; ++i)
    {
        epochs.InvalidateAmmoScope(bot);
        auto current = epochs.CurrentAmmoScope(bot);
        check(current && current > previous);
        check(epochs.CurrentAmmoScope(owner) == ownerScope);
        check(epochs.CurrentLogin(bot) == botLogin);
        check(epochs.CurrentLogin(owner) == ownerLogin);
        check(epochs.CurrentInvitation(bot) == botInvitation);
        check(epochs.CurrentInvitation(owner) == ownerInvitation);
        previous = current;
    }
    epochs.RetireLogin(bot);
    check(!epochs.CurrentAmmoScope(bot));
    check(!epochs.CurrentLogin(bot));
    check(!epochs.CurrentInvitation(bot));
    epochs.InvalidateAmmoScope(bot);
    check(!epochs.CurrentAmmoScope(bot));
    check(epochs.IssueLogin(bot) != botLogin);
    check(epochs.CurrentAmmoScope(bot) > previous);
    check(epochs.CurrentAmmoScope(owner) == ownerScope);
    check(!epochs.CurrentAmmoScope(unrelated));
    std::cout << checks << " identity continuity checks passed\n";
}
