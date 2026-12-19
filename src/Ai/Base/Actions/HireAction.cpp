/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "HireAction.h"
#include "Event.h"
#include "PlayerbotAI.h"
#include "RandomPlayerbotMgr.h"
#include "WorldSession.h"

#if __has_include("CharacterPurchaseAdmissionGuard.h")
#include "CharacterPurchaseAdmissionGuard.h"
namespace
{
    template<class Session>
    bool ExperimentalOwnershipEnabled()
    {
        if constexpr (requires { Session::ProtectedWriteOwnershipEnabled(); })
            return Session::ProtectedWriteOwnershipEnabled();
        return false;
    }
}
#endif

bool HireAction::Execute(Event /*event*/)
{
    Player* master = GetMaster();
    if (!master)
        return false;

    if (!RandomPlayerbotMgr::instance().IsRandomBot(bot))
        return false;

    uint32 account = master->GetSession()->GetAccountId();
    QueryResult results = CharacterDatabase.Query("SELECT COUNT(*) FROM characters WHERE account = {}", account);

    uint32 charCount = 10;
    if (results)
    {
        Field* fields = results->Fetch();
        charCount = uint32(fields[0].Get<uint64>());
    }

    if (charCount >= 10)
    {
        botAI->TellMaster("You already have the maximum number of characters");
        return false;
    }

    if (bot->GetLevel() > master->GetLevel())
    {
        botAI->TellMaster("You cannot hire higher level characters than you");
        return false;
    }

    uint32 discount = RandomPlayerbotMgr::instance().GetTradeDiscount(bot, master);
    uint32 m = 1 + (bot->GetLevel() / 10);
    uint32 moneyReq = m * 5000 * bot->GetLevel();
    if (discount < moneyReq)
    {
        std::ostringstream out;
        out << "You cannot hire me - I barely know you. Make sure you have at least " << chat->formatMoney(moneyReq)
            << " as a trade discount";
        botAI->TellMaster(out.str());
        return false;
    }

#if __has_include("CharacterPurchaseAdmissionGuard.h")
    // Hiring changes account ownership through the legacy asynchronous raw
    // writer. It cannot transfer an attached, leased bot safely yet.
    // Refuse before changing money, removing the bot or reporting success.
    // A retained/uncertain purchase remains blocked even with the experiment off.
    if (ExperimentalOwnershipEnabled<WorldSession>() ||
        !Acore::CharacterWriteOrdering::MayLoadWithoutPendingPurchase(bot->GetGUID().GetCounter(), false))
    {
        botAI->TellMaster("Character hiring is unavailable while protected ownership or purchase reconciliation is required.");
        return false;
    }
#endif

    botAI->TellMaster("I will join you at your next relogin");

    // Remove can synchronously log out and destroy the Player and its
    // session. Capture the identity before relinquishing that ownership.
    uint32 const botGuid = bot->GetGUID().GetCounter();
    bot->SetMoney(moneyReq);
    RandomPlayerbotMgr::instance().Remove(bot);
    CharacterDatabase.Execute("UPDATE characters SET account = {} WHERE guid = {}", account, botGuid);

    return true;
}
