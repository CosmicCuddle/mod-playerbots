/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutoGearNativeCatalog.h"

#include <algorithm>
#include <utility>

#if __has_include("CatalogWorldSources.h")
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include "CatalogWorldSources.h"
#elif __has_include("CatalogStartupSources.h") && __has_include("CatalogPlacements.h") && \
                                                                __has_include("CatalogAcquisition.h")
#include "CatalogAcquisition.h"
#include "CatalogPlacements.h"
#include "CatalogStartupSources.h"
#include "DBCStores.h"
#include "ObjectMgr.h"
#include "SpellMgr.h"
#endif

namespace PlayerbotsAutoGearCatalog
{
NativeCatalogEvidence CaptureNativeCatalogEvidence()
{
    NativeCatalogEvidence evidence;
#if __has_include("CatalogWorldSources.h")
    if (auto const source = GetCatalogWorldSources())
    {
        evidence.startup = source->startup;
        evidence.placement = std::shared_ptr<CatalogPlacements const>(source, &source->placements);
        evidence.acquisition = std::shared_ptr<CatalogAcquisition const>(source, &source->acquisition);
    }
    else
        evidence.problems.push_back(CatalogProblem::CombinedGenerationMissing);
#elif __has_include("CatalogStartupSources.h") && __has_include("CatalogPlacements.h") && \
                                                                __has_include("CatalogAcquisition.h")
    evidence.problems.push_back(CatalogProblem::CombinedGenerationMissing);
    auto const startup = GetCatalogStartupSources();
    if (!startup)
    {
        evidence.problems.push_back(CatalogProblem::StartupSourcesUnavailable);
        return evidence;
    }

    auto const dbcGeneration = GetCatalogAcquisitionDbcGeneration();
    auto const spellGeneration = sSpellMgr->GetCatalogSpellGeneration();
    auto placement = sObjectMgr->CopyCatalogPlacements();
    auto acquisition = sObjectMgr->CopyCatalogAcquisition();
    if (GetCatalogStartupSources() != startup || GetCatalogAcquisitionDbcGeneration() != dbcGeneration ||
        sSpellMgr->GetCatalogSpellGeneration() != spellGeneration)
    {
        evidence.problems.push_back(CatalogProblem::SourceChangedDuringCapture);
        return evidence;
    }

    evidence.startup = startup;
    if (placement)
        evidence.placement = std::make_shared<CatalogPlacements>(std::move(*placement));
    else
        evidence.problems.push_back(CatalogProblem::PlacementUnavailable);
    if (acquisition)
        evidence.acquisition = std::make_shared<CatalogAcquisition>(std::move(*acquisition));
    else
        evidence.problems.push_back(CatalogProblem::AcquisitionUnavailable);

    if (!startup->creatureLoot.empty() || !startup->chestLoot.empty() || !startup->containerLoot.empty() ||
        !startup->referenceLoot.empty())
    {
        evidence.problems.push_back(CatalogProblem::LootConditionsUnproved);
        evidence.problems.push_back(CatalogProblem::LootPlacementUnproved);
    }
    if (!startup->ordinaryVendorOffers.empty())
        evidence.problems.push_back(CatalogProblem::VendorConditionsUnproved);
    if (!startup->trainerBindings.empty() ||
        (evidence.acquisition &&
         (!evidence.acquisition->spells.empty() || !evidence.acquisition->skillSpells.empty() ||
          std::ranges::any_of(evidence.acquisition->items,
                              [](CatalogItemAcquisition const& item) { return !item.spells.empty(); }))))
        evidence.problems.push_back(CatalogProblem::CraftConditionsUnproved);
    if (evidence.acquisition && !evidence.acquisition->quests.empty())
        evidence.problems.push_back(CatalogProblem::QuestConditionsUnproved);
    if (evidence.acquisition &&
        (!evidence.acquisition->killReputation.empty() ||
         std::ranges::any_of(evidence.acquisition->quests,
                             [](CatalogQuestAcquisition const& quest) { return !quest.reputation.empty(); }) ||
         std::ranges::any_of(evidence.acquisition->items,
                             [](CatalogItemAcquisition const& item) { return item.requiredReputationFaction != 0; })))
        evidence.problems.push_back(CatalogProblem::ReputationConditionsUnproved);
#else
    evidence.problems.push_back(CatalogProblem::CoreApiMissing);
#endif
    return evidence;
}

#if defined(COSMIC_PB65_CALLER_SOURCE_CATALOG) && COSMIC_PB65_CALLER_SOURCE_CATALOG == 1
namespace
{
using NativeLoot = std::multimap<std::uint32_t, LootCatalogRow const*>;

NativeLoot IndexLoot(std::vector<LootCatalogRow> const& table)
{
    NativeLoot index;
    for (auto const& row : table)
        index.emplace(row.entry, &row);
    return index;
}

struct LootCandidates
{
    std::set<std::uint32_t> ordinary;
    std::set<std::uint32_t> withheld;
};

constexpr std::uint16_t DefaultLootMode = 1;
using ReferencePath = std::set<std::uint32_t>;

struct LootRates
{
    float referenceAmount;
    bool referenceRollEnabled;
    std::unordered_set<std::uint32_t> zeroRateItems;
};

void VisitLoot(NativeLoot const& table, NativeLoot const& references, std::uint32_t root, bool ordinary,
               LootRates const& rates, ReferencePath& path, LootCandidates& items)
{
    auto const [first, last] = table.equal_range(root);
    std::map<std::uint8_t, float> precedingChance;
    for (auto it = first; it != last; ++it)
    {
        LootCatalogRow const& row = *it->second;
        bool const defaultMode = (row.lootMode & DefaultLootMode) != 0;
        bool possible = defaultMode;
        if (row.group && defaultMode)
        {
            // Native groups resolve explicit chance entries before their equal-chance entries.
            auto& before = precedingChance[row.group];
            possible = before < 100.0f;
            before += row.chance;
        }
        else if (!row.group)
            possible = possible && row.chance > 0.0f &&
                       (row.chance >= 100.0f ||
                        (row.reference ? rates.referenceRollEnabled : !rates.zeroRateItems.contains(row.item)));

        bool const proved = ordinary && possible && !row.conditioned && !row.needsQuest;
        if (!row.reference)
        {
            if (row.item)
                (proved ? items.ordinary : items.withheld).insert(row.item);
            continue;
        }

        // A grouped reference's group belongs to its parent, not the referenced template.
        if (path.insert(row.reference).second)
        {
            VisitLoot(references, references, row.reference, proved && (row.maxCount * rates.referenceAmount >= 1.0f),
                      rates, path, items);
            path.erase(row.reference);
        }
    }
}

using SpawnPlacements = std::unordered_map<std::uint32_t, CatalogPlacement const*>;
using ObjectPlacements = std::unordered_map<std::uint32_t, CatalogGameObjectPlacement const*>;
using RelationPlacements = std::map<std::uint32_t, Access::SourceLocations>;

constexpr Access::CatalogStageMask VanillaStages = (Access::CatalogStageMask{1} << 8u) - 1u;
constexpr std::uint32_t NpcVendor = 0x80;
constexpr std::uint32_t NpcQuestGiver = 0x02;

bool Ordinary(CatalogPlacement const& place) { return place.provenance == CatalogPlacementProvenance::Ordinary; }

void AddSourceLocations(Access::SourceLocations& out, CatalogPlacement const& placement)
{
    for (std::uint8_t diff = 0; diff < Master::DifficultyCount; ++diff)
        if (placement.spawnMask & (1u << diff))
            out.emplace_back(placement.mapId, diff);
}

// Positive world facts are limited to ordinary Vanilla continents and proven normal dungeon entry.
// Scripted raid admission and individual requirements need a separate caller-context proof.
void ProjectLocations(CatalogWorldSources const& source, CatalogRows& rows)
{
    for (auto const& context : source.locations)
        if (!context.expansion && !context.constrained && context.minLevel <= 60 &&
            (!context.maxLevel || context.maxLevel >= context.minLevel) && context.difficulty == 0 &&
            ((context.map == 0 || context.map == 1) || (context.dungeon && !context.raid)))
        {
            Access::LocationSourceProof proof{VanillaStages, {context.minLevel, context.maxLevel}};
            for (auto const& requirement : context.personal)
                proof.entrance.push_back({static_cast<Access::EntranceFact>(requirement.fact),
                                          static_cast<Access::EntranceTeam>(requirement.team), requirement.id});
            rows.proof.locations.emplace(Access::SourceLocation{context.map, context.difficulty}, std::move(proof));
        }
}

void ProjectPlacements(CatalogWorldSources const& source, CatalogRows& rows, SpawnPlacements& creatures,
                       ObjectPlacements& objects, RelationPlacements& questGivers, RelationPlacements& objectGivers)
{
    for (auto const& creature : source.placements.creatures)
        creatures.emplace(creature.placement.spawnId, &creature.placement);
    for (auto const& association : source.placements.creatureLoot)
    {
        auto const found = creatures.find(association.spawnId);
        if (found == creatures.end() || !Ordinary(*found->second) || association.visibilityConditioned ||
            association.difficulty >= Master::DifficultyCount)
            continue;
        auto const& place = *found->second;
        if (association.attackable)
            rows.creatureSpawns.push_back(
                {association.spawnEntry, place.mapId, static_cast<std::uint8_t>(1u << association.difficulty)});
        if (association.factionUnrestricted && (association.npcFlags & NpcQuestGiver))
            questGivers[association.spawnEntry].emplace_back(place.mapId, association.difficulty);
        if (association.factionUnrestricted && association.vendorGossipUnrestricted &&
            (association.npcFlags & NpcVendor))
            rows.proof.vendorLocations[association.spawnEntry].emplace_back(place.mapId, association.difficulty);
    }
    for (auto const& object : source.placements.gameObjects)
    {
        objects.emplace(object.placement.spawnId, &object);
        if (Ordinary(object.placement) && !object.visibilityConditioned && object.interactable)
        {
            AddSourceLocations(rows.proof.gameObjects[object.entry], object.placement);
            if (object.questGiver)
                AddSourceLocations(objectGivers[object.entry], object.placement);
        }
    }
}

void ProjectLoot(CatalogWorldSources const& source, CatalogRows& rows, SpawnPlacements const& creatures,
                 ObjectPlacements const& objects)
{
    auto const references = IndexLoot(source.startup->referenceLoot);
    LootRates const rates{source.referenceLootRate,
                          source.referenceRollEnabled,
                          {source.zeroRateLootItems.begin(), source.zeroRateLootItems.end()}};
    auto const project = [&](NativeLoot const& table, std::uint32_t root, std::optional<Master::ResolvedDropRow> drop)
    {
        LootCandidates items;
        ReferencePath path;
        VisitLoot(table, references, root, drop.has_value(), rates, path, items);
        for (auto item : items.ordinary)
        {
            auto row = *drop;
            row.item = item;
            rows.resolvedDrops.push_back(row);
        }
        rows.withheldLootItems.insert(rows.withheldLootItems.end(), items.withheld.begin(), items.withheld.end());
    };

    auto const creatureLoot = IndexLoot(source.startup->creatureLoot);
    std::set<std::uint32_t> located;
    for (auto const& association : source.placements.creatureLoot)
    {
        if (!association.lootId || !*association.lootId)
            continue;
        auto const place = creatures.find(association.spawnId);
        if (place == creatures.end() || !Ordinary(*place->second) || association.visibilityConditioned ||
            !association.attackable || association.difficulty >= Master::DifficultyCount)
        {
            project(creatureLoot, *association.lootId, std::nullopt);
            continue;
        }
        located.insert(*association.lootId);
        project(creatureLoot, *association.lootId,
                Master::ResolvedDropRow{0, place->second->mapId, association.difficulty, association.sourceDifficulty});
    }
    for (auto const& encounter : source.placements.encounterLoot)
        if (encounter.lootId && *encounter.lootId)
        {
            located.insert(*encounter.lootId);
            project(creatureLoot, *encounter.lootId, std::nullopt);
        }
    for (auto it = creatureLoot.begin(); it != creatureLoot.end(); it = creatureLoot.upper_bound(it->first))
        if (!located.contains(it->first))
            project(creatureLoot, it->first, std::nullopt);

    auto const chestLoot = IndexLoot(source.startup->chestLoot);
    located.clear();
    for (auto const& chest : source.placements.chestLoot)
    {
        if (!chest.lootId || !*chest.lootId)
            continue;
        auto const place = objects.find(chest.spawnId);
        if (place == objects.end() || !Ordinary(place->second->placement) || place->second->visibilityConditioned ||
            !place->second->interactable || chest.lockId || chest.questId)
        {
            project(chestLoot, *chest.lootId, std::nullopt);
            continue;
        }
        located.insert(*chest.lootId);
        for (std::uint8_t diff = 0; diff < Master::DifficultyCount; ++diff)
            if (place->second->placement.spawnMask & (1u << diff))
                project(chestLoot, *chest.lootId,
                        Master::ResolvedDropRow{0, place->second->placement.mapId, diff, diff});
    }
    for (auto it = chestLoot.begin(); it != chestLoot.end(); it = chestLoot.upper_bound(it->first))
        if (!located.contains(it->first))
            project(chestLoot, it->first, std::nullopt);

    auto const containers = IndexLoot(source.startup->containerLoot);
    located.clear();
    located.insert(source.placements.containerLootItems.begin(), source.placements.containerLootItems.end());
    for (auto it = containers.begin(); it != containers.end(); it = containers.upper_bound(it->first))
    {
        auto const root = it->first;
        LootCandidates items;
        ReferencePath path;
        VisitLoot(containers, references, root, located.contains(root), rates, path, items);
        for (auto item : items.ordinary)
            rows.itemLoot.push_back({root, item, 0});
        rows.withheldLootItems.insert(rows.withheldLootItems.end(), items.withheld.begin(), items.withheld.end());
    }
}

void ProjectVendors(CatalogWorldSources const& source, CatalogRows& rows)
{
    for (std::size_t i = 0; i < source.startup->ordinaryVendorOffers.size(); ++i)
    {
        auto const& offer = source.startup->ordinaryVendorOffers[i];
        rows.vendorItems.push_back(offer.itemId);
        auto const& cost = source.vendorRequirements[i];
        if (cost.sellerEntry != offer.sellerEntry || cost.itemId != offer.itemId ||
            cost.extendedCostId != offer.extendedCostId || !rows.proof.vendorLocations.contains(offer.sellerEntry) ||
            !offer.requiredItems || cost.conditioned || cost.honor || cost.arena || cost.arenaRating)
            continue;
        bool valid = true;
        for (std::size_t slot = 0; slot < cost.requiredCounts.size(); ++slot)
            if (cost.requiredCounts[slot] != ((*offer.requiredItems)[slot] ? 1u : 0u))
                valid = false;
        if (!valid)
            continue;
        rows.vendorOffers.push_back({offer.sellerEntry, offer.itemId, *offer.requiredItems});
        rows.proof.vendors.emplace(Access::VendorProofKey{offer.sellerEntry, offer.itemId, *offer.requiredItems},
                                   VanillaStages);
    }
}

void AddQuestLocations(std::vector<CatalogQuestStarter> const& relations, RelationPlacements const& creatureGivers,
                       RelationPlacements const& objectGivers, CatalogRows& rows, bool starter)
{
    for (auto const& relation : relations)
    {
        if (relation.poolId || relation.kind == CatalogQuestSourceKind::Seasonal)
            continue;
        auto const& placements = relation.kind == CatalogQuestSourceKind::Creature ? creatureGivers : objectGivers;
        auto const found = placements.find(relation.entry);
        if (found == placements.end())
            continue;
        auto& quest = rows.proof.quests[relation.questId];
        auto& out = starter ? quest.starters : quest.enders;
        out.insert(out.end(), found->second.begin(), found->second.end());
    }
}

void ProjectQuests(CatalogWorldSources const& source, CatalogRows& rows, RelationPlacements const& questGivers,
                   RelationPlacements const& objectGivers)
{
    AddQuestLocations(source.acquisition.questStarters, questGivers, objectGivers, rows, true);
    AddQuestLocations(source.questEnders, questGivers, objectGivers, rows, false);
    std::unordered_set<std::uint32_t> conditional(source.questsWithExtraConditions.begin(),
                                                  source.questsWithExtraConditions.end());
    for (auto const& quest : source.acquisition.quests)
    {
        for (auto const* rewards : {&quest.fixedRewards, &quest.choiceRewards})
            for (auto const& reward : *rewards)
                rows.questRewardItems.push_back(reward.itemId);
        auto const proof = rows.proof.quests.find(quest.questId);
        bool const knownChain = std::ranges::all_of(quest.prerequisiteQuests, [&](auto requirement)
                                                    { return requirement > 0 && requirement == quest.previousQuest; });
        if (proof == rows.proof.quests.end() || proof->second.starters.empty() || proof->second.enders.empty() ||
            quest.disabled || quest.provenance != CatalogQuestProvenance::OrdinaryStarter ||
            quest.requiresExplorationOrScript || quest.seasonalEventId || quest.minLevel > 60 ||
            (quest.maxLevel && quest.maxLevel < quest.minLevel) || quest.exclusiveGroup || quest.breadcrumbFor ||
            !knownChain || !quest.prerequisiteChainQuests.empty() || quest.repeatable || quest.sourceSpell ||
            conditional.contains(quest.questId) || quest.previousQuest < 0)
            continue;
        Master::QuestRow row{};
        row.id = quest.questId;
        std::size_t rewardIndex = 0;
        for (auto const* rewards : {&quest.fixedRewards, &quest.choiceRewards})
            for (auto const& reward : *rewards)
                if (reward.resolves && rewardIndex < row.rewards.size())
                    row.rewards[rewardIndex++] = reward.itemId;
        bool complete = quest.requiredItems.size() <= row.items.size() && quest.objectives.size() <= row.npcOrGo.size();
        for (std::size_t i = 0; complete && i < quest.requiredItems.size(); ++i)
        {
            auto const& item = quest.requiredItems[i];
            complete = item.resolves && item.count == 1 && item.itemId != quest.grantedItem.itemId;
            row.items[i] = item.itemId;
        }
        for (std::size_t i = 0; complete && i < quest.objectives.size(); ++i)
        {
            auto const& objective = quest.objectives[i];
            complete = objective.entry && objective.count == 1;
            row.npcOrGo[i] = objective.entry;
        }
        if (!complete)
            continue;
        auto& requirements = proof->second;
        requirements.eligibleStages = VanillaStages;
        requirements.levels = {quest.minLevel, quest.maxLevel};
        requirements.raceMask = quest.raceMask;
        requirements.classMask = quest.classMask;
        requirements.requiredSkill = quest.requiredSkill;
        requirements.skillRank = quest.requiredSkillRank;
        requirements.minFaction = quest.requiredMinFaction;
        requirements.minStanding = quest.requiredMinStanding;
        requirements.maxFaction = quest.requiredMaxFaction;
        requirements.maxStanding = quest.requiredMaxStanding;
        rows.quests.push_back(row);
        rows.questChains.push_back({quest.questId, quest.previousQuest, 0, false});
    }
}

void ProjectAcquisition(CatalogWorldSources const& source, CatalogRows& rows)
{
    std::multimap<std::uint32_t, std::uint32_t> teaches;
    std::unordered_set<std::uint32_t> disabled(source.disabledCraftSpells.begin(), source.disabledCraftSpells.end());
    for (auto const& effect : source.acquisition.spells)
    {
        if (disabled.contains(effect.spellId))
            continue;
        if (effect.kind == CatalogSpellEffectKind::LearnSpell)
            teaches.emplace(effect.spellId, effect.targetId);
        else
            rows.crafts.push_back({effect.spellId, effect.targetId});
    }

    auto const add = [&](std::uint32_t spell, Master::SpellSource kind, std::uint32_t entry)
    {
        rows.spellSources.push_back({spell, kind, entry});
        auto const [first, last] = teaches.equal_range(spell);
        for (auto it = first; it != last; ++it)
            rows.spellSources.push_back({it->second, kind, entry});
    };
    // Retain the competing taught path. Native teaching requirements are still unavailable to a stage-only check.
    if (source.acquisition.ordinaryTrainerSpells)
        for (auto const& trainer : *source.acquisition.ordinaryTrainerSpells)
            add(trainer.spellId, Master::SpellSource::Taught, 0);
    for (auto const& skill : source.acquisition.skillSpells)
        if (skill.resolves)
            add(skill.spellId, Master::SpellSource::Taught, 0);

    for (auto const& item : source.acquisition.items)
    {
        if (item.requiredReputationFaction)
        {
            rows.itemReputations.push_back({item.itemId, item.requiredReputationFaction});
            rows.proof.itemStanding.emplace(item.itemId, Access::ItemStandingRequirement{item.requiredReputationFaction,
                                                                                         item.requiredReputationRank});
        }
        if (item.requiredSkill || item.requiredSpell)
            rows.proof.itemsWithUnknownRequirements.insert(item.itemId);
        for (auto const& spell : item.spells)
            if (spell.resolves && spell.spellId > 0 && (spell.trigger == 0 || spell.trigger == 6))
                // Without a verified native cast/learn gate, record competing provenance only.
                add(static_cast<std::uint32_t>(spell.spellId), Master::SpellSource::Taught, 0);
    }
    for (auto const& quest : source.acquisition.quests)
        if (quest.rewardSpell && *quest.rewardSpell)
            // A reward can teach a recipe with separate usability and reagent requirements.
            add(*quest.rewardSpell, Master::SpellSource::Taught, 0);
}
}  // namespace

CatalogFrame CaptureNativeCatalogFrame()
{
    CatalogFrame frame;
    auto const source = GetCatalogWorldSources();
    if (!source)
    {
        frame.problems.push_back(CatalogProblem::CombinedGenerationMissing);
        return frame;
    }
    if (!source->startup || source->vendorRequirements.size() != source->startup->ordinaryVendorOffers.size())
    {
        frame.problems.push_back(CatalogProblem::VendorConditionsUnproved);
        return frame;
    }

    auto& rows = frame.rows;
    SpawnPlacements creatures;
    ObjectPlacements objects;
    RelationPlacements questGivers, objectGivers;
    ProjectLocations(*source, rows);
    ProjectPlacements(*source, rows, creatures, objects, questGivers, objectGivers);
    ProjectLoot(*source, rows, creatures, objects);
    ProjectVendors(*source, rows);
    ProjectQuests(*source, rows, questGivers, objectGivers);
    ProjectAcquisition(*source, rows);
    std::unordered_set<std::uint32_t> const disabledLoot(source->disabledLootItems.begin(),
                                                         source->disabledLootItems.end());
    std::erase_if(rows.resolvedDrops, [&](auto const& drop) { return disabledLoot.contains(drop.item); });
    std::erase_if(rows.itemLoot, [&](auto const& drop) { return disabledLoot.contains(drop.item); });
    rows.withheldLootItems.insert(rows.withheldLootItems.end(), source->disabledLootItems.begin(),
                                  source->disabledLootItems.end());
    std::ranges::sort(rows.withheldLootItems);
    auto const duplicate = std::ranges::unique(rows.withheldLootItems);
    rows.withheldLootItems.erase(duplicate.begin(), duplicate.end());

    if (GetCatalogWorldSources() != source)
    {
        frame.problems.push_back(CatalogProblem::SourceChangedDuringCapture);
        return frame;
    }
    frame.generation = source;
    frame.receipts.fill({frame.generation, true});
    return frame;
}
#endif

CatalogSource MakeNativeCatalogSource()
{
#if defined(COSMIC_PB65_CALLER_SOURCE_CATALOG) && COSMIC_PB65_CALLER_SOURCE_CATALOG == 1
    return {[] { return CaptureNativeCatalogFrame(); }, [] { return Generation{GetCatalogWorldSources()}; }};
#else
    return {[]
            {
                CatalogFrame frame;
                frame.problems = CaptureNativeCatalogEvidence().problems;
                if (frame.problems.empty())
                    frame.problems.push_back(CatalogProblem::CombinedGenerationMissing);
                return frame;
            },
            [] { return Generation{}; }};
#endif
}
}  // namespace PlayerbotsAutoGearCatalog
