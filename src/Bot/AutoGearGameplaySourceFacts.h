/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_GAMEPLAY_SOURCE_FACTS_H
#define PLAYERBOTS_AUTOGEAR_GAMEPLAY_SOURCE_FACTS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "AutoGearMasterSourceIndex.h"

namespace PlayerbotsAutoGearMasterSource
{
// Recipe and reputation transformations adapted from CosmicCuddle/mod-playerbots at
// 1cfa0ff19b0e9aa698aee32ebcb96a619c0e6f73.
struct ItemSpellRow
{
    std::uint32_t item = 0;
    std::array<std::int32_t, 5> spells{};
    std::array<std::uint8_t, 5> triggers{};
};

struct QuestSpellRow
{
    std::uint32_t quest = 0;
    std::int32_t rewardSpell = 0;
    std::uint32_t displaySpell = 0;
};

struct CraftSpellInputs
{
    std::span<std::uint32_t const> trainerSpells{};
    std::span<std::uint32_t const> skillSpells{};
    std::span<ItemSpellRow const> itemSpells{};
    std::span<QuestSpellRow const> questSpells{};
    std::multimap<std::uint32_t, std::uint32_t> learns;
};

struct KillReputationRow
{
    std::uint32_t creature = 0;
    std::uint32_t faction = 0;
    float gain = 0.0f;
};

struct QuestReputationRow
{
    std::uint32_t quest = 0;
    std::array<std::uint32_t, 5> factions{};
    std::array<std::int32_t, 5> values{};
    std::array<std::int32_t, 5> overrides{};
};

struct ReputationSourceInputs
{
    std::span<KillReputationRow const> kills{};
    std::span<QuestReputationRow const> quests{};
};

// Reference lists have already been expanded for the ordinary seller by the caller.
struct OrdinaryVendorOfferRow
{
    std::uint32_t seller = 0;
    std::uint32_t item = 0;
    std::uint32_t extendedCost = 0;
};

struct OrdinaryVendorSourceInputs
{
    std::span<OrdinaryVendorOfferRow const> offers{};
    std::map<std::uint32_t, std::array<std::uint32_t, 5>> requiredItems;
};

struct GameplaySourceInputs
{
    // Engage a category once its inputs are complete, including an empty result.
    std::optional<CraftSpellInputs> crafts;
    std::optional<ReputationSourceInputs> reputation;
    std::optional<OrdinaryVendorSourceInputs> vendors;
};

struct GameplaySourceFacts
{
    std::vector<SpellSourceRow> spellSources;
    std::vector<ReputationSourceRow> reputationSources;
    std::vector<VendorOfferRow> vendorOffers;
};

// These transformations require complete inputs for their three categories. Other WorldRows still
// have to be collected and validated before a catalog can be published.
[[nodiscard]] inline std::optional<GameplaySourceFacts> ResolveGameplaySourceFacts(GameplaySourceInputs const& input)
{
    if (!input.crafts || !input.reputation || !input.vendors)
        return std::nullopt;

    GameplaySourceFacts facts;
    facts.vendorOffers.reserve(input.vendors->offers.size());
    for (OrdinaryVendorOfferRow const& row : input.vendors->offers)
    {
        if (!row.seller || !row.item)
            return std::nullopt;

        VendorOfferRow offer{row.seller, row.item, {}};
        if (row.extendedCost)
        {
            auto const cost = input.vendors->requiredItems.find(row.extendedCost);
            if (cost == input.vendors->requiredItems.end())
                return std::nullopt;
            offer.costItems = cost->second;
        }
        facts.vendorOffers.push_back(offer);
    }

    for (KillReputationRow const& kill : input.reputation->kills)
        if (kill.faction && kill.creature && kill.gain > 0.0f)
            facts.reputationSources.push_back({kill.faction, false, kill.creature});

    for (QuestReputationRow const& quest : input.reputation->quests)
        for (std::size_t i = 0; i < quest.factions.size(); ++i)
        {
            bool const gains = quest.overrides[i] != 0 ? quest.overrides[i] > 0 : quest.values[i] > 0;
            if (quest.factions[i] && gains)
                facts.reputationSources.push_back({quest.factions[i], true, quest.quest});
        }

    constexpr std::uint8_t ItemSpellTriggerOnUse = 0;
    constexpr std::uint8_t ItemSpellTriggerLearnSpell = 6;
    // A learn effect inherits the source of the teaching spell for one step.
    auto const addSpell = [&](std::int64_t spell, SpellSource kind, std::uint32_t id)
    {
        if (spell <= 0 || spell > std::numeric_limits<std::uint32_t>::max())
            return;
        auto const spellId = static_cast<std::uint32_t>(spell);
        facts.spellSources.push_back({spellId, kind, id});
        auto const [first, last] = input.crafts->learns.equal_range(spellId);
        for (auto learned = first; learned != last; ++learned)
            if (learned->second)
                facts.spellSources.push_back({learned->second, kind, id});
    };
    for (std::uint32_t spell : input.crafts->trainerSpells)
        addSpell(spell, SpellSource::Taught, 0);
    for (std::uint32_t spell : input.crafts->skillSpells)
        addSpell(spell, SpellSource::Taught, 0);
    for (ItemSpellRow const& row : input.crafts->itemSpells)
        for (std::size_t i = 0; i < row.spells.size(); ++i)
            if (row.triggers[i] == ItemSpellTriggerOnUse || row.triggers[i] == ItemSpellTriggerLearnSpell)
                addSpell(row.spells[i], SpellSource::Item, row.item);
    for (QuestSpellRow const& row : input.crafts->questSpells)
    {
        addSpell(row.rewardSpell, SpellSource::Quest, row.quest);
        addSpell(row.displaySpell, SpellSource::Quest, row.quest);
    }
    return facts;
}
}  // namespace PlayerbotsAutoGearMasterSource

#endif
