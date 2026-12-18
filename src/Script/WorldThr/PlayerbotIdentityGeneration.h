/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PLAYERBOTIDENTITYGENERATION_H
#define PLAYERBOTS_PLAYERBOTIDENTITYGENERATION_H

#include "ObjectGuid.h"
#include <cstdint>
#include <limits>
#include <mutex>
#include <unordered_map>

class PlayerbotIdentityGeneration
{
public:
    enum class PassByIdentity : std::uint8_t { Unknown, RandomBot, Human };

    static PlayerbotIdentityGeneration& Instance()
    {
        static PlayerbotIdentityGeneration generations;
        return generations;
    }

    std::uint64_t IssueLogin(ObjectGuid guid, PassByIdentity identity = PassByIdentity::Unknown)
    {
        if (!guid.IsPlayer())
            return 0;
        std::lock_guard<std::mutex> lock(_mutex);
        std::uint64_t const key = guid.GetRawValue();
        _invitations.erase(key);
        if (_nextLogin == std::numeric_limits<std::uint64_t>::max())
        {
            _logins.erase(key);
            _ammoScope.erase(key);
            return 0;
        }
        std::uint64_t generation = _nextLogin++;
        _logins[key] = LoginRecord{generation, identity};
        AdvanceAmmoScopeLocked(key);
        return generation;
    }

    std::uint64_t CurrentLogin(ObjectGuid guid) const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto const it = _logins.find(guid.GetRawValue());
        return it == _logins.end() ? 0 : it->second.generation;
    }

    // Positive publication from the existing world-thread bot login path only.
    // Readers must still check the current headless session and autonomy.
    // Return the login generation as evidence, never a player pointer.
    std::uint64_t CurrentPassByRandomBotLogin(ObjectGuid guid) const
    {
        if (!guid.IsPlayer())
            return 0;
        std::lock_guard<std::mutex> lock(_mutex);
        auto const it = _logins.find(guid.GetRawValue());
        return it != _logins.end() && it->second.identity == PassByIdentity::RandomBot ?
            it->second.generation : 0;
    }

    std::uint64_t CurrentPassByHumanLogin(ObjectGuid guid) const
    {
        if (!guid.IsPlayer())
            return 0;
        std::lock_guard<std::mutex> lock(_mutex);
        auto const it = _logins.find(guid.GetRawValue());
        return it != _logins.end() && it->second.identity == PassByIdentity::Human ?
            it->second.generation : 0;
    }

    // A client character with AI attached is no longer an eligible human.
    // Do not retire its existing general login/invitation/ammo generations.
    // Conservative: no re-publication until another verified normal login.
    void RevokePassByHuman(ObjectGuid guid)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _logins.find(guid.GetRawValue());
        if (it != _logins.end() && it->second.identity == PassByIdentity::Human)
            it->second.identity = PassByIdentity::Unknown;
    }

    void RetireLogin(ObjectGuid guid)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        std::uint64_t const key = guid.GetRawValue();
        _logins.erase(key);
        _invitations.erase(key);
        _ammoScope.erase(key);
    }

    // Independent from login and invitation epochs: do not invalidate
    // unrelated queued guild/group work on a ranged weapon or scope change.
    std::uint64_t CurrentAmmoScope(ObjectGuid guid) const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto const it = _ammoScope.find(guid.GetRawValue());
        return it == _ammoScope.end() ? 0 : it->second;
    }

    void InvalidateAmmoScope(ObjectGuid guid)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto const key = guid.GetRawValue();
        if (_logins.find(key) != _logins.end())
            AdvanceAmmoScopeLocked(key);
    }

    std::uint64_t IssueInvitation(ObjectGuid guid)
    {
        if (!guid.IsPlayer())
            return 0;
        std::lock_guard<std::mutex> lock(_mutex);
        std::uint64_t const key = guid.GetRawValue();
        if (_nextInvitation == std::numeric_limits<std::uint64_t>::max())
        {
            _invitations.erase(key);
            return 0;
        }
        std::uint64_t generation = _nextInvitation++;
        _invitations[key] = generation;
        return generation;
    }

    std::uint64_t CurrentInvitation(ObjectGuid guid) const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto const it = _invitations.find(guid.GetRawValue());
        return it == _invitations.end() ? 0 : it->second;
    }

private:
    PlayerbotIdentityGeneration() = default;
    void AdvanceAmmoScopeLocked(std::uint64_t key)
    {
        if (_nextAmmoScope == std::numeric_limits<std::uint64_t>::max())
            _ammoScope.erase(key);
        else
            _ammoScope[key] = _nextAmmoScope++;
    }
    mutable std::mutex _mutex;
    struct LoginRecord
    {
        std::uint64_t generation;
        PassByIdentity identity;
    };
    std::unordered_map<std::uint64_t, LoginRecord> _logins;
    std::unordered_map<std::uint64_t, std::uint64_t> _invitations;
    std::unordered_map<std::uint64_t, std::uint64_t> _ammoScope;
    std::uint64_t _nextAmmoScope = 1;
    std::uint64_t _nextLogin = 1;
    std::uint64_t _nextInvitation = 1;
};

#endif
