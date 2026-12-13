/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutoGearVanillaCommandPlan.h"

#if __has_include("CatalogWorldSources.h") && __has_include("ScriptMgr.h")
#include "CatalogWorldSources.h"
#include "DBCStores.h"
#include "Item.h"
#include "Player.h"
#include "ReputationMgr.h"
#include "ScriptMgr.h"
#include "WorldSession.h"
#endif

namespace PlayerbotsAutoGearSelection
{
namespace Access = PlayerbotsAutoGearSourceAccess;
namespace Catalog = PlayerbotsAutoGearCatalog;

#if defined(COSMIC_PB65_CALLER_SOURCE_CATALOG) && COSMIC_PB65_CALLER_SOURCE_CATALOG == 1 && \
    defined(COSMIC_PB59_AUTOGEAR_PROGRESSION_API) && COSMIC_PB59_AUTOGEAR_PROGRESSION_API == 1
namespace
{
void ReadEntranceFacts(Player const& player, CatalogWorldSources const& source, Access::CallerSourceFacts& caller)
{
    for (auto const& location : source.locations)
    {
        if (location.constrained || location.expansion || location.raid || location.difficulty != 0)
            continue;
        for (auto const& requirement : location.personal)
        {
            bool present = false;
            switch (requirement.fact)
            {
                case CatalogEntranceFact::Item:
                    present = player.HasItemCount(requirement.id, 1, false);
                    break;
                case CatalogEntranceFact::RewardedQuest:
                    present = player.GetQuestRewardStatus(requirement.id);
                    break;
                case CatalogEntranceFact::Achievement:
                    present = player.HasAchieved(requirement.id);
                    break;
            }
            if (present)
                caller.entranceFacts[static_cast<std::size_t>(requirement.fact)].insert(requirement.id);
        }
    }
}

void ReadAcquisitionFacts(Player const& player, CatalogWorldSources const& source, Access::CallerSourceFacts& caller)
{
    auto const readReputation = [&](uint32 id)
    {
        if (id && !caller.reputation.contains(id))
            if (auto const* faction = sFactionStore.LookupEntry(id); faction && faction->CanHaveReputation())
                caller.reputation.emplace(id, player.GetReputationMgr().GetReputation(faction));
    };

    for (auto const& item : source.acquisition.items)
        if (auto const id = item.requiredReputationFaction; id && !caller.ranks.contains(id))
            if (auto const* faction = sFactionStore.LookupEntry(id); faction && faction->CanHaveReputation())
                caller.ranks.emplace(id, uint32(player.GetReputationMgr().GetRank(faction)));

    for (auto const& quest : source.acquisition.quests)
    {
        if (quest.disabled || quest.provenance != CatalogQuestProvenance::OrdinaryStarter)
            continue;
        if (quest.requiredSkill && !caller.skills.contains(quest.requiredSkill))
            caller.skills.emplace(quest.requiredSkill, player.GetBaseSkillValue(quest.requiredSkill));
        readReputation(quest.requiredMinFaction);
        readReputation(quest.requiredMaxFaction);
    }
}

bool ReadEquipmentAverages(Player const& player, VerifiedVanillaCommander& commander)
{
    uint32 total = 0;
    uint32 occupied = 0;
    uint32 combatSlots = 0;
    for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
    {
        if (!PlayerbotsAutoGearExec::IsCombatSlot(slot))
            continue;

        ++combatSlots;
        if (auto const* item = player.GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
        {
            auto const* definition = item->GetTemplate();
            if (!definition)
                return false;
            total += definition->ItemLevel;
            ++occupied;
        }
    }
    commander.levelingAverage = combatSlots ? total / combatSlots : 0;
    commander.occupiedSlotAverage = occupied ? total / occupied : 0;
    return true;
}
}  // namespace
#endif

bool ValidateNativeVanillaCommandCandidates(Player& requester, Catalog::CatalogPublisher& catalog,
                                            Catalog::Generation const& generation, CommandForm form,
                                            std::uint32_t scoreLimit, std::uint32_t botLevel,
                                            std::uint32_t qualityLimit, PlayerbotsAutoGearSlots::Layout const& slots,
                                            Access::Gates gates, std::span<VanillaEquipmentCandidate const> candidates)
{
#if defined(COSMIC_PB65_CALLER_SOURCE_CATALOG) && COSMIC_PB65_CALLER_SOURCE_CATALOG == 1 && \
    defined(COSMIC_PB59_AUTOGEAR_PROGRESSION_API) && COSMIC_PB59_AUTOGEAR_PROGRESSION_API == 1
    auto const source = GetCatalogWorldSources();
    auto const* session = requester.GetSession();
    if (!source || generation != source || !session || session->GetPlayer() != &requester || session->IsHeadless() ||
        session->PlayerLoading() || session->PlayerLogout() || !requester.IsInWorld())
        return false;

    uint8 const race = requester.getRace(true);
    if (race < RACE_HUMAN || race > RACE_TROLL)
        return false;

    VerifiedVanillaCommander commander;
    if (!sScriptMgr->TryReadPB59AutoGearProgression(&requester, commander.rawStage, commander.effectiveStage) ||
        GetCatalogWorldSources() != source || requester.GetSession() != session ||
        !ReadEquipmentAverages(requester, commander))
        return false;

    auto& facts = commander.sourceFacts;
    facts.level = requester.GetLevel();
    facts.raceMask = requester.getRaceMask();
    facts.classMask = requester.getClassMask();
    switch (requester.GetTeamId(true))
    {
        case TEAM_ALLIANCE:
            facts.team = Access::EntranceTeam::Alliance;
            break;
        case TEAM_HORDE:
            facts.team = Access::EntranceTeam::Horde;
            break;
        default:
            return false;
    }
    ReadEntranceFacts(requester, *source, facts);
    ReadAcquisitionFacts(requester, *source, facts);
    commander.generation = source;
    return ValidateVanillaCommandCandidates(catalog, generation, form, commander, scoreLimit, botLevel, qualityLimit,
                                            slots, gates, candidates);
#else
    (void)requester;
    (void)catalog;
    (void)generation;
    (void)form;
    (void)scoreLimit;
    (void)botLevel;
    (void)qualityLimit;
    (void)slots;
    (void)gates;
    (void)candidates;
    return false;
#endif
}
}  // namespace PlayerbotsAutoGearSelection
