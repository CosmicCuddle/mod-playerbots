/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <span>
#include <vector>

#include "AutoGearGameplaySourceFacts.h"
#include "AutoGearSourceAccess.h"

namespace
{
namespace Catalog = PlayerbotsAutoGearMasterSource;
namespace Access = PlayerbotsAutoGearSourceAccess;

enum class OfferOrigin
{
    Ordinary,
    EventOffer,
    EventOnlySeller
};

struct OfferEvidence
{
    Catalog::OrdinaryVendorOfferRow offer;
    OfferOrigin origin;
};

struct TrainerBinding
{
    std::uint32_t trainer;
    bool ordinary;
};

struct TrainerRecord
{
    std::uint32_t id;
    std::span<std::uint32_t const> spells;
};

enum class Acquisition
{
    Other,
    SkillValue,
    SkillLearn
};

struct SkillAbility
{
    std::uint32_t spell;
    Acquisition acquisition;
};

// The synthetic input starts at the existing loader's accepted, expanded offer boundary.
std::vector<Catalog::OrdinaryVendorOfferRow> CopyOrdinaryOffers(std::span<OfferEvidence const> offers)
{
    std::vector<Catalog::OrdinaryVendorOfferRow> ordinary;
    for (auto const& evidence : offers)
        if (evidence.origin == OfferOrigin::Ordinary)
            ordinary.push_back(evidence.offer);
    return ordinary;
}

std::optional<std::vector<std::uint32_t>> CopyTrainerSpells(std::span<TrainerRecord const> records,
                                                            std::optional<std::span<TrainerBinding const>> bindings)
{
    if (!bindings)
        return std::nullopt;

    std::vector<std::uint32_t> spells;
    for (auto const& binding : *bindings)
    {
        if (!binding.ordinary)
            continue;
        auto const trainer = std::ranges::find(records, binding.trainer, &TrainerRecord::id);
        if (trainer == records.end())
            return std::nullopt;
        spells.insert(spells.end(), trainer->spells.begin(), trainer->spells.end());
    }
    return spells;
}

std::vector<std::uint32_t> CopyAutomaticSkillSpells(std::span<SkillAbility const> abilities)
{
    std::vector<std::uint32_t> spells;
    for (auto const& ability : abilities)
        if (ability.acquisition == Acquisition::SkillLearn || ability.acquisition == Acquisition::SkillValue)
            spells.push_back(ability.spell);
    return spells;
}

unsigned checks = 0;
unsigned failures = 0;

void Check(bool condition, char const* label)
{
    ++checks;
    if (condition)
        return;
    ++failures;
    std::cerr << label << '\n';
}

void TestVendors()
{
    constexpr std::uint32_t Currency = 901;
    constexpr std::uint32_t ReferenceCost = 15;
    constexpr std::uint32_t NoItemCost = 16;
    constexpr std::uint32_t BaseSeller = 10;
    constexpr std::uint32_t OtherSeller = 20;
    constexpr std::uint32_t EventSeller = 30;
    constexpr std::uint32_t ReferenceItem = 601;
    constexpr std::uint32_t GoldItem = 602;
    constexpr std::uint32_t HonorItem = 603;
    constexpr std::uint32_t EventItem = 604;
    constexpr std::uint32_t EventSellerItem = 605;

    constexpr OfferEvidence offers[] = {
        {{BaseSeller, ReferenceItem, ReferenceCost}, OfferOrigin::Ordinary},
        {{OtherSeller, ReferenceItem, ReferenceCost}, OfferOrigin::Ordinary},
        {{BaseSeller, GoldItem, 0}, OfferOrigin::Ordinary},
        {{BaseSeller, HonorItem, NoItemCost}, OfferOrigin::Ordinary},
        {{BaseSeller, EventItem, 0}, OfferOrigin::EventOffer},
        {{BaseSeller, ReferenceItem, 0}, OfferOrigin::EventOffer},
        {{EventSeller, EventSellerItem, 0}, OfferOrigin::EventOnlySeller},
    };
    auto const ordinary = CopyOrdinaryOffers(offers);
    Catalog::GameplaySourceInputs input;
    input.crafts.emplace();
    input.reputation.emplace();
    Check(!Catalog::ResolveGameplaySourceFacts(input), "Missing ordinary vendor category must block facts");
    input.vendors.emplace();
    auto const empty = Catalog::ResolveGameplaySourceFacts(input);
    Check(empty && empty->vendorOffers.empty(), "Completed empty vendor category must resolve");
    input.vendors->offers = ordinary;
    input.vendors->requiredItems[NoItemCost] = {};
    Check(!Catalog::ResolveGameplaySourceFacts(input), "Unresolved cost must not become a free ordinary offer");
    input.vendors->requiredItems[ReferenceCost] = {0, Currency};

    auto const facts = Catalog::ResolveGameplaySourceFacts(input);
    Check(facts && facts->vendorOffers.size() == 4, "Event offers and an event-only seller should be excluded");
    if (!facts || facts->vendorOffers.size() != 4)
        return;

    auto const& rows = facts->vendorOffers;
    Check(rows[0].vendor == BaseSeller && rows[1].vendor == OtherSeller && rows[0].item == ReferenceItem &&
              rows[1].item == ReferenceItem && rows[0].costItems == std::array<std::uint32_t, 5>{0, Currency} &&
              rows[0].costItems == rows[1].costItems,
          "An expanded reference offer must keep its cost for both actual sellers");
    Check(rows[2].item == GoldItem && rows[3].item == HonorItem &&
              rows[2].costItems == std::array<std::uint32_t, 5>{} && rows[2].costItems == rows[3].costItems,
          "Both a zero cost ID and a resolved itemless cost must emit an offer");

    constexpr Catalog::CreatureTemplateRow creatures[] = {{BaseSeller, {}, 0}, {OtherSeller, {}, 0}, {40, {}, 40}};
    constexpr Catalog::SpawnRow spawns[] = {{BaseSeller, 0, 1}, {OtherSeller, 0, 1}, {40, 309, 1}};
    constexpr Catalog::LootRow loot[] = {{40, Currency, 0}};
    auto const index = Catalog::SourceIndex::Build(
        {.creatureLoot = loot, .creatures = creatures, .creatureSpawns = spawns, .vendorOffers = rows});
    Access::Filter const early{&index, 0};
    Access::Filter const zg{&index, 3};
    Check(!early.Allows(ReferenceItem) && zg.Allows(ReferenceItem),
          "Event offer must not bypass the ordinary item cost");
    Check(early.Allows(GoldItem) && early.Allows(HonorItem), "Resolved itemless offers keep existing source policy");
    Check(!zg.Allows(EventItem) && !zg.Allows(EventSellerItem), "Excluded evidence must not give any source");
}

void TestTrainerAndRecipeSources()
{
    constexpr std::array first{101u};
    constexpr std::array second{102u};
    constexpr std::array unbound{103u};
    constexpr std::array eventOnly{104u};
    TrainerRecord const trainers[] = {{1, first}, {2, second}, {3, unbound}, {4, eventOnly}};
    constexpr TrainerBinding bindings[] = {{1, true}, {2, true}, {4, false}};
    constexpr TrainerBinding dangling[] = {{5, true}};
    using Bindings = std::span<TrainerBinding const>;
    auto const complete = CopyTrainerSpells(trainers, Bindings{bindings});
    auto const empty = CopyTrainerSpells(trainers, Bindings{});
    Check(empty && empty->empty(), "Completed empty trainer links must resolve");
    Check(!CopyTrainerSpells(trainers, std::nullopt), "Missing trainer links must remain unavailable");
    Check(!CopyTrainerSpells(trainers, Bindings{dangling}), "Unresolved ordinary trainer link must block projection");
    Check(complete && *complete == std::vector<std::uint32_t>{101, 102}, "Both ordinary trainers must be enumerated");
    if (!complete)
        return;

    constexpr SkillAbility abilities[] = {
        {105, Acquisition::SkillValue}, {106, Acquisition::SkillLearn}, {107, Acquisition::Other}};
    auto const skillSpells = CopyAutomaticSkillSpells(abilities);
    constexpr Catalog::ItemSpellRow items[] = {{201, {108, 109, 110}, {6, 0, 1}}};
    // The second quest has only the display spell. The first has a positive cast spell,
    // so its display fallback is not included in the projected acquisition facts.
    Catalog::QuestSpellRow quests[] = {{301, 111, 113}, {302, 0, 112}};
    for (auto& quest : quests)
        if (quest.rewardSpell > 0)
            quest.displaySpell = 0;

    Catalog::GameplaySourceInputs const input{
        Catalog::CraftSpellInputs{*complete, skillSpells, items, quests, {{108, 114}}},
        Catalog::ReputationSourceInputs{},
        Catalog::OrdinaryVendorSourceInputs{},
    };
    auto const facts = Catalog::ResolveGameplaySourceFacts(input);
    Check(facts && facts->spellSources.size() == 9, "Expected ordinary trainer, skill, item and quest sources");
    if (!facts)
        return;

    auto const has = [&](std::uint32_t spell, Catalog::SpellSource kind, std::uint32_t source = 0)
    {
        return std::ranges::any_of(facts->spellSources, [&](auto const& row)
                                   { return row.spell == spell && row.kind == kind && row.id == source; });
    };
    Check(has(101, Catalog::SpellSource::Taught) && has(102, Catalog::SpellSource::Taught) &&
              !has(103, Catalog::SpellSource::Taught) && !has(104, Catalog::SpellSource::Taught),
          "Only ordinary mapped trainer spells should enter recipe facts");
    Check(has(105, Catalog::SpellSource::Taught) && has(106, Catalog::SpellSource::Taught) &&
              !has(107, Catalog::SpellSource::Taught),
          "Both automatic skill acquisition modes should enter recipe facts");
    Check(has(108, Catalog::SpellSource::Item, 201) && has(109, Catalog::SpellSource::Item, 201) &&
              has(114, Catalog::SpellSource::Item, 201) && !has(110, Catalog::SpellSource::Item, 201),
          "Recipe learn and on-use facts should retain their item and existing learn edge");
    Check(has(111, Catalog::SpellSource::Quest, 301) && has(112, Catalog::SpellSource::Quest, 302) &&
              !has(113, Catalog::SpellSource::Quest, 301),
          "Quest facts should use the effective reward spell and preserve the quest ID");
}
}  // namespace

int main()
{
    TestVendors();
    TestTrainerAndRecipeSources();
    std::cout << checks - failures << '/' << checks << " vendor and trainer projection checks passed\n";
    return failures ? 1 : 0;
}
