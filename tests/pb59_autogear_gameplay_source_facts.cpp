/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>

#include "AutoGearGameplaySourceFacts.h"
#include "AutoGearSourceAccess.h"

namespace
{
namespace Catalog = PlayerbotsAutoGearMasterSource;
namespace Access = PlayerbotsAutoGearSourceAccess;

unsigned checks = 0;
unsigned failures = 0;

void Check(bool condition, char const* message)
{
    ++checks;
    if (!condition)
    {
        ++failures;
        std::cerr << message << '\n';
    }
}

void CheckCategoryAvailability()
{
    auto input = Catalog::GameplaySourceInputs{};
    Check(!Catalog::ResolveGameplaySourceFacts(input), "Absent categories should not yield catalog facts");
    input.crafts.emplace();
    input.reputation.emplace();
    input.vendors.emplace();
    auto const empty = Catalog::ResolveGameplaySourceFacts(input);
    Check(empty && empty->spellSources.empty() && empty->reputationSources.empty() && empty->vendorOffers.empty(),
          "Three completed empty categories should yield empty facts");

    auto missing = input;
    missing.crafts.reset();
    Check(!Catalog::ResolveGameplaySourceFacts(missing), "Missing craft rows should be unavailable");
    missing = input;
    missing.reputation.reset();
    Check(!Catalog::ResolveGameplaySourceFacts(missing), "Missing reputation rows should be unavailable");
    missing = input;
    missing.vendors.reset();
    Check(!Catalog::ResolveGameplaySourceFacts(missing), "Missing ordinary vendor rows should be unavailable");

    constexpr Catalog::OrdinaryVendorOfferRow unresolved[] = {{10, 600, 12}};
    input.vendors->offers = unresolved;
    Check(!Catalog::ResolveGameplaySourceFacts(input), "An unresolved extended cost should not turn into a free offer");
    input.vendors->requiredItems[12] = {};
    auto const honorOnly = Catalog::ResolveGameplaySourceFacts(input);
    Check(honorOnly && honorOnly->vendorOffers.size() == 1 &&
              honorOnly->vendorOffers.front().costItems == std::array<std::uint32_t, 5>{},
          "A completed cost with no required items should retain the ordinary offer");
}

void CheckSourcePolicy()
{
    constexpr std::uint32_t OpenCreature = 10;
    constexpr std::uint32_t RaidCreature = 20;
    constexpr std::uint32_t Recipe = 201;
    constexpr std::uint32_t Currency = 202;
    constexpr std::uint32_t EarnRepQuest = 30;
    constexpr std::uint32_t KillFaction = 40;
    constexpr std::uint32_t QuestFaction = 41;

    constexpr std::uint32_t TrainerCraft = 301;
    constexpr std::uint32_t SkillCraft = 302;
    constexpr std::uint32_t RecipeCraft = 303;
    constexpr std::uint32_t QuestCraft = 304;
    constexpr std::uint32_t UnknownCraft = 305;
    constexpr std::uint32_t UseItemCraft = 306;
    constexpr std::uint32_t CurrencyOffer = 401;
    constexpr std::uint32_t FreeOffer = 402;
    constexpr std::uint32_t RaidSellerOffer = 403;
    constexpr std::uint32_t KillRepItem = 501;
    constexpr std::uint32_t QuestRepItem = 502;

    constexpr std::uint32_t trainerSpells[] = {101, 0};
    constexpr std::uint32_t skillSpells[] = {102};
    constexpr Catalog::ItemSpellRow itemSpells[] = {{Recipe, {103, 104, 105, -9, 0}, {6, 0, 1, 0, 0}}};
    constexpr Catalog::QuestSpellRow questSpells[] = {{EarnRepQuest, -7, 106}};
    constexpr Catalog::KillReputationRow kills[] = {
        {RaidCreature, KillFaction, 2.0f},
        {OpenCreature, KillFaction, -2.0f},
        {OpenCreature, KillFaction, 0.0f},
    };
    constexpr Catalog::QuestReputationRow quests[] = {
        {EarnRepQuest, {QuestFaction, KillFaction}, {-1, 1}, {5, -5}},
    };
    constexpr Catalog::OrdinaryVendorOfferRow offers[] = {
        {OpenCreature, CurrencyOffer, 15},
        {OpenCreature, FreeOffer, 0},
        {RaidCreature, RaidSellerOffer, 0},
    };

    Catalog::GameplaySourceInputs const input{
        Catalog::CraftSpellInputs{trainerSpells, skillSpells, itemSpells, questSpells, {{103, 107}, {107, 108}}},
        Catalog::ReputationSourceInputs{kills, quests},
        Catalog::OrdinaryVendorSourceInputs{offers, {{15, {Currency}}}},
    };
    auto const facts = Catalog::ResolveGameplaySourceFacts(input);
    Check(facts.has_value(), "Complete source rows should resolve");
    if (!facts)
        return;

    Check(facts->spellSources.size() == 6, "Only supported spell triggers and one learn edge should emit source facts");
    Check(facts->reputationSources.size() == 2,
          "Only positive kill gains and positive effective quest rewards should emit sources");
    Check(facts->vendorOffers.size() == 3 && facts->vendorOffers.front().vendor == OpenCreature &&
              facts->vendorOffers.front().costItems == std::array<std::uint32_t, 5>{Currency},
          "An expanded vendor offer should retain its ordinary seller and item cost");

    constexpr Catalog::CreatureTemplateRow creatures[] = {
        {OpenCreature, {}, OpenCreature},
        {RaidCreature, {}, RaidCreature},
    };
    constexpr Catalog::SpawnRow spawns[] = {{OpenCreature, 0, 1}, {RaidCreature, 309, 1}};
    constexpr Catalog::LootRow loot[] = {
        {RaidCreature, Recipe, 0},
        {RaidCreature, Currency, 0},
        {OpenCreature, KillRepItem, 0},
        {OpenCreature, QuestRepItem, 0},
    };
    Catalog::QuestRow quest;
    quest.id = EarnRepQuest;
    quest.items[0] = Currency;
    constexpr Catalog::CraftRow crafts[] = {
        {101, TrainerCraft}, {102, SkillCraft},   {107, RecipeCraft},
        {106, QuestCraft},   {108, UnknownCraft}, {104, UseItemCraft},
    };
    constexpr Catalog::ItemReputationRow requirements[] = {{KillRepItem, KillFaction}, {QuestRepItem, QuestFaction}};

    Catalog::WorldRows rows;
    rows.creatures = creatures;
    rows.creatureSpawns = spawns;
    rows.creatureLoot = loot;
    rows.quests = std::span<Catalog::QuestRow const>(&quest, 1);
    rows.crafts = crafts;
    rows.spellSources = facts->spellSources;
    rows.vendorOffers = facts->vendorOffers;
    rows.itemReputations = requirements;
    rows.reputationSources = facts->reputationSources;
    auto const catalog = Catalog::SourceIndex::Build(rows);
    Access::Filter const early{&catalog, 0};
    Access::Filter const open{&catalog, 3};

    for (auto item : {TrainerCraft, SkillCraft, FreeOffer})
        Check(early.Allows(item) && open.Allows(item), "Ordinary source should remain reachable");
    for (auto item : {RecipeCraft, QuestCraft, UseItemCraft, CurrencyOffer, RaidSellerOffer, KillRepItem, QuestRepItem})
        Check(!early.Allows(item) && open.Allows(item), "Dependent source should follow the existing Zul'Gurub gate");
    Check(!early.Allows(UnknownCraft) && !open.Allows(UnknownCraft),
          "A spell with no supported acquisition route should remain unavailable");
}
}  // namespace

int main()
{
    CheckCategoryAvailability();
    CheckSourcePolicy();
    std::cout << "checks=" << checks << " failures=" << failures << '\n';
    return failures == 0 ? 0 : 1;
}
