// Runtime AutoGear under the commanding player's Individual Progression cap.
// Drives the same ResolveCommand -> ResolveAutoGearRoute -> PlanExecution -> Execute path the
// world-thread command uses, against a fake inventory with failure injection.
// This is a model of the live adapter: it does not prove Worldserver or client gameplay.
#include <algorithm>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "AutoGearCapCommand.h"
#include "AutoGearMasterSourceIndex.h"
#include "AutoGearSlotPolicy.h"
#include "AutoGearStorageTransaction.h"

namespace
{
using namespace PlayerbotsAutoGearExec;
using PlayerbotsAutoGearSelection::CommandForm;

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, std::string const& what)
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        std::cerr << "FAIL: " << what << "\n";
    }
}

constexpr PlayerbotsAutoGearSlots::Layout Layout = {0, 1, 3, 4, 6, 7, 10, 11, 12, 13, 15, 16, 17, 18};
auto const Searched = [](std::uint32_t level, std::uint8_t slot)
{ return PlayerbotsAutoGearSlots::SearchAtLevel(level, slot, Layout); };

// Candidate the fake factory can create for every combat slot.
struct Candidate
{
    std::uint32_t entry;
    std::uint32_t itemLevel;
    std::uint32_t quality = PlayerbotsAutoGearSelection::QualityEpic;
    std::uint32_t requiredLevel = 1;
    bool sourceAllowed = true;
    bool wearable = true;
};

constexpr std::uint8_t SlotOffHand = 16;

// Positions for the transaction runner: equipment 0xFF00|slot, bag slot index 0x0100|index.
constexpr std::uint16_t EquipPos(std::uint8_t slot) { return static_cast<std::uint16_t>(0xFF00u | slot); }
constexpr std::uint16_t BagPos(std::uint32_t index) { return static_cast<std::uint16_t>(0x0100u | index); }

// What CanUnequipItem's script hook does while a strip is planned and validated (Grok F1).
enum class PlanHook
{
    None,
    AddsItem,        // puts a new item into a free bag slot; the plan stays valid
    TakesPlanned,    // takes away an item that was planned to move
    Logout,          // the bot starts logging out
    TakesAndBlocks   // takes away a planned item and the plan is then refused
};

// How an injected StripToBags move fails.
enum class MoveFault
{
    ReturnFalse,      // refuses before moving
    Throw,            // throws before moving
    MoveThenThrow,    // moves the item, then throws
    ClaimWithoutMove  // reports success without moving
};

class FakeInventory
{
public:
    std::array<ItemFact, EquipmentSlots> equipped{};
    std::map<std::uint32_t, ItemFact> bags;  // bag slot index -> item
    std::uint32_t bagCapacity = 16;
    std::vector<Candidate> catalog;              // factory candidates, any slot
    std::map<std::uint8_t, Candidate> bisTable;  // BiS rows
    std::uint32_t botLevel = 80;
    std::uint64_t nextGuid = 1000;

    // Failure injection.
    bool stripRefuses = false;      // the exact plan cannot be made (stale facts, script hook)
    PlanHook planHook = PlanHook::None;  // what the unequip hook does while the strip is planned
    bool loggedOut = false;
    bool stripNoSpace = false;      // the exact plan finds too few empty bag slots
    int failStripMove = -1;         // the Nth forward StripToBags move fails (0-based, across strips)
    MoveFault fault = MoveFault::ReturnFalse;
    bool failRollback = false;      // every restore move fails
    int loseContextAtMove = -1;     // the bot leaves the world before the Nth forward move
    int replaceBeforeMove = -1;     // a different item takes the source slot before the Nth move
    bool factoryIgnoresCap = false;
    bool factoryMailsOriginal = false;  // the factory loses one original (Core mail path)
    bool failDestroy = false;
    bool failBisEquip = false;
    bool failBisRestore = false;

    // Observations.
    int moves = 0;         // item moves of any kind
    int stripCalls = 0;
    int forwardMoves = 0;  // attempted forward strip moves
    int factoryRuns = 0;
    bool lastIncremental = true;
    std::uint32_t lastFactoryCap = 0;
    std::uint32_t lastFactoryQuality = 0;
    int bisRuns = 0;
    int finisherRuns = 0;
    int destroyed = 0;
    int originalsDestroyed = 0;
    std::vector<std::uint64_t> originals;

    void Equip(std::uint8_t slot, std::uint32_t entry, std::uint32_t itemLevel)
    {
        equipped[slot] = {nextGuid++, entry, itemLevel};
        originals.push_back(equipped[slot].guid);
    }

    Snapshot Capture() const
    {
        Snapshot snapshot;
        snapshot.equipped = equipped;
        for (ItemFact const& item : equipped)
            if (item.guid)
                snapshot.carried.push_back(item.guid);
        for (auto const& [index, item] : bags)
            snapshot.carried.push_back(item.guid);
        snapshot.freeBagSlots = FreeBagSlots();
        return snapshot;
    }

    std::uint32_t FreeBagSlots() const
    {
        return bags.size() >= bagCapacity ? 0 : bagCapacity - static_cast<std::uint32_t>(bags.size());
    }

    // Exact, all-or-nothing strip through the real transaction runner. Like PrepareEquipmentStorage
    // the plan puts the off-hand first and gives every item its own empty bag slot.
    StripResult StripToBags(std::uint32_t slotMask)
    {
        ++stripCalls;
        // Like the adapter: "nothing changed" only if the whole inventory and context are unchanged
        // across planning, whose unequip checks run script hooks.
        auto fingerprint = [&]()
        {
            std::vector<std::uint64_t> print{loggedOut ? 1u : 0u};
            for (ItemFact const& item : equipped)
                print.push_back(item.guid);
            for (auto const& [index, item] : bags)
                print.insert(print.end(), {index + 1u, item.guid});
            return print;
        };
        auto const before = fingerprint();
        switch (planHook)
        {
            case PlanHook::None:
                break;
            case PlanHook::AddsItem:
                bags[bagCapacity - 1] = {nextGuid++, 998, 1};
                break;
            case PlanHook::TakesPlanned:
            case PlanHook::TakesAndBlocks:
                for (ItemFact& item : equipped)
                    if (item.guid)
                    {
                        item = {};
                        break;
                    }
                break;
            case PlanHook::Logout:
                loggedOut = true;
                break;
        }
        if (fingerprint() != before)
            return StripResult::RecoveryRequired;
        if (stripRefuses || planHook == PlanHook::TakesAndBlocks)
            return StripResult::Refused;
        std::vector<std::uint8_t> slots;
        if (slotMask & (1u << SlotOffHand) && equipped[SlotOffHand].guid)
            slots.push_back(SlotOffHand);
        for (std::uint8_t slot = 0; slot < EquipmentSlots; ++slot)
            if (slot != SlotOffHand && (slotMask & (1u << slot)) && IsCombatSlot(slot) && equipped[slot].guid)
                slots.push_back(slot);
        if (slots.empty())
            return StripResult::Refused;
        std::vector<PlayerbotsAutoGearStorage::ExactMove> plan;
        std::uint32_t index = 0;
        for (std::uint8_t slot : slots)
        {
            while (index < bagCapacity && bags.count(index))
                ++index;
            if (stripNoSpace || index >= bagCapacity)
                return StripResult::NoSpace;
            plan.push_back({{equipped[slot].guid, EquipPos(slot), BagPos(index)}, 1, 0});
            ++index;
        }

        bool contextLost = false;
        // Called before each move's preflight: a different item (same slot, new GUID) can appear there.
        auto contextValid = [&]()
        {
            if (replaceBeforeMove >= 0 && forwardMoves == replaceBeforeMove &&
                static_cast<std::size_t>(replaceBeforeMove) < plan.size())
            {
                // Another actor moves the original to a spare bag slot and equips a different item.
                std::uint8_t const slot = plan[replaceBeforeMove].position.source & 255;
                std::uint32_t spare = bagCapacity - 1;
                bags[spare] = equipped[slot];
                equipped[slot] = {nextGuid++, 999, 1};
                replaceBeforeMove = -1;
            }
            return !contextLost && !loggedOut;
        };
        auto inspect = [&](std::uint16_t position) -> std::optional<PlayerbotsAutoGearStorage::ExactSlot>
        {
            ItemFact const* item = Slot(position);
            if (!item)
                return std::nullopt;
            return PlayerbotsAutoGearStorage::ExactSlot{item->guid, 0, item->guid ? 1u : 0u};
        };
        auto moveExact = [&](PlayerbotsAutoGearStorage::ExactMove const& move, bool restore)
        {
            if (restore)
            {
                if (failRollback)
                    return false;
                return Relocate(move.position.destination, move.position.source, move.position.itemGuid);
            }
            int const n = forwardMoves++;
            if (n == loseContextAtMove)
            {
                contextLost = true;
                return false;
            }
            if (n != failStripMove)
                return Relocate(move.position.source, move.position.destination, move.position.itemGuid);
            switch (fault)
            {
                case MoveFault::ReturnFalse:
                    return false;
                case MoveFault::Throw:
                    throw std::runtime_error("injected");
                case MoveFault::MoveThenThrow:
                    Relocate(move.position.source, move.position.destination, move.position.itemGuid);
                    throw std::runtime_error("injected");
                case MoveFault::ClaimWithoutMove:
                    return true;
            }
            return false;
        };
        switch (PlayerbotsAutoGearStorage::Execute(plan, true, inspect, contextValid, moveExact))
        {
            case PlayerbotsAutoGearStorage::TransactionStatus::Committed:
                return StripResult::Done;
            case PlayerbotsAutoGearStorage::TransactionStatus::RolledBack:
                return StripResult::Restored;
            case PlayerbotsAutoGearStorage::TransactionStatus::RecoveryRequired:
                return StripResult::RecoveryRequired;
            case PlayerbotsAutoGearStorage::TransactionStatus::Rejected:
                break;
        }
        return StripResult::Refused;
    }

    bool RunFactory(std::uint32_t quality, std::uint32_t cap, bool incremental)
    {
        ++factoryRuns;
        lastIncremental = incremental;
        lastFactoryCap = cap;
        lastFactoryQuality = quality;
        if (factoryMailsOriginal)
            for (std::uint64_t guid : originals)
                if (Remove(guid))
                    break;
        for (std::uint8_t slot = 0; slot < EquipmentSlots; ++slot)
        {
            if (!Searched(botLevel, slot))
                continue;
            Candidate const* best = nullptr;
            for (Candidate const& candidate : catalog)
                if ((factoryIgnoresCap || candidate.itemLevel <= cap) && candidate.quality <= quality &&
                    (candidate.requiredLevel != 0 || PlayerbotsAutoGearSlots::IsStarterLevel(botLevel)) &&
                    candidate.requiredLevel <= botLevel && candidate.sourceAllowed && candidate.wearable &&
                    (!best || candidate.itemLevel > best->itemLevel))
                    best = &candidate;
            if (!best)
                continue;
            if (equipped[slot].guid)
            {
                if (!incremental || best->itemLevel <= equipped[slot].itemLevel)
                    continue;
                if (!FactoryMoveToBags(slot))
                    continue;
            }
            equipped[slot] = {nextGuid++, best->entry, best->itemLevel};
        }
        return true;
    }

    bool ApplyBisOverlay(std::uint32_t cap)
    {
        ++bisRuns;
        for (auto const& [slot, candidate] : bisTable)
        {
            if (!PlayerbotsAutoGearSlots::AllowsBisSlot(botLevel, slot, Layout) ||
                !AllowsBisCandidate(slot, candidate.itemLevel, candidate.quality, cap, lastFactoryQuality) ||
                candidate.requiredLevel > botLevel || !candidate.sourceAllowed || !candidate.wearable ||
                equipped.at(slot).entry == candidate.entry)
                continue;
            ItemFact const previous = equipped[slot];
            if (previous.guid)
            {
                StripResult const strip = StripToBags(1u << slot);
                if (strip == StripResult::RecoveryRequired)
                    return false;
                if (strip != StripResult::Done)
                    continue;
            }
            if (failBisEquip)
            {
                if (failBisRestore)
                    return false;  // the previous item stays in the bags
                for (auto it = bags.begin(); it != bags.end(); ++it)
                    if (it->second.guid == previous.guid)
                    {
                        equipped[slot] = it->second;
                        bags.erase(it);
                        ++moves;
                        break;
                    }
                continue;
            }
            equipped[slot] = {nextGuid++, candidate.entry, candidate.itemLevel};
        }
        return true;
    }

    void ApplyFinishers(std::uint32_t /*cap*/) { ++finisherRuns; }

    bool DestroyCreatedEquipped(std::uint8_t slot, std::uint64_t guid)
    {
        if (failDestroy || equipped[slot].guid != guid)
            return false;
        for (std::uint64_t original : originals)
            if (original == guid)
                ++originalsDestroyed;
        equipped[slot] = {};
        ++destroyed;
        return true;
    }

    std::uint32_t MaxEquippedNewItemLevel() const
    {
        std::uint32_t maximum = 0;
        for (ItemFact const& item : equipped)
        {
            bool original = false;
            for (std::uint64_t guid : originals)
                original = original || guid == item.guid;
            if (item.guid && !original)
                maximum = std::max(maximum, item.itemLevel);
        }
        return maximum;
    }

    std::size_t OwnedOriginalsStillCarried() const
    {
        std::size_t count = 0;
        for (std::uint64_t guid : originals)
        {
            bool found = false;
            for (ItemFact const& item : equipped)
                found = found || item.guid == guid;
            for (auto const& [index, item] : bags)
                found = found || item.guid == guid;
            count += found ? 1 : 0;
        }
        return count;
    }

private:
    // Nullptr for a position that does not exist (unknown, never "empty").
    ItemFact* Slot(std::uint16_t position)
    {
        static ItemFact empty;
        empty = {};
        if ((position >> 8) == 0xFF)
            return (position & 255) < EquipmentSlots ? &equipped[position & 255] : nullptr;
        std::uint32_t const index = position & 255;
        if ((position >> 8) != 0x01 || index >= bagCapacity)
            return nullptr;
        auto it = bags.find(index);
        return it == bags.end() ? &empty : &it->second;
    }

    // Identity-checked move into an empty position; never merges or overwrites.
    bool Relocate(std::uint16_t from, std::uint16_t to, std::uint64_t guid)
    {
        ItemFact* source = Slot(from);
        ItemFact* target = Slot(to);
        if (!source || !target || source->guid != guid || target->guid)
            return false;
        ItemFact const item = *source;
        if ((from >> 8) == 0xFF)
            equipped[from & 255] = {};
        else
            bags.erase(from & 255);
        if ((to >> 8) == 0xFF)
            equipped[to & 255] = item;
        else
            bags[to & 255] = item;
        ++moves;
        return true;
    }

    // The factory's own per-slot replacement (incremental forms): first empty bag slot.
    bool FactoryMoveToBags(std::uint8_t slot)
    {
        for (std::uint32_t index = 0; index < bagCapacity; ++index)
            if (!bags.count(index))
                return Relocate(EquipPos(slot), BagPos(index), equipped[slot].guid);
        return false;
    }

    bool Remove(std::uint64_t guid)
    {
        for (ItemFact& item : equipped)
            if (item.guid == guid)
            {
                item = {};
                return true;
            }
        for (auto it = bags.begin(); it != bags.end(); ++it)
            if (it->second.guid == guid)
            {
                bags.erase(it);
                return true;
            }
        return false;
    }

public:
    bool Untouched() const
    {
        return moves == 0 && forwardMoves == 0 && factoryRuns == 0 && bisRuns == 0 && finisherRuns == 0;
    }
};

FakeInventory StandardInventory()
{
    FakeInventory inventory;
    inventory.catalog = {{100, 50}, {101, 66}, {102, 67}, {103, 78}, {104, 79}, {105, 92}, {106, 200}};
    return inventory;
}

CommandFacts MaxLevelSender(std::uint8_t stage, std::uint32_t slotLevel = 90)
{
    CommandFacts facts;
    facts.commandEnabled = true;
    facts.altCommandAllowed = true;
    facts.qualityLimit = 4;
    facts.randomBot = true;
    facts.randomAccount = true;
    facts.progressionKnown = true;
    facts.rawStage = stage;
    facts.effectiveStage = stage;
    facts.senderLevel = 60;
    facts.senderSlotsComplete = true;
    facts.senderIsMaster = true;
    facts.sourcesAvailable = true;
    for (std::uint8_t slot = 0; slot < EquipmentSlots; ++slot)
        if (IsCombatSlot(slot))
            facts.senderSlots[slot] = slotLevel;
    return facts;
}

struct Run
{
    ResolvedCommand resolved;
    Outcome outcome;
};

Run Execute(CommandFacts const& facts, FakeInventory& inventory)
{
    Run run;
    run.resolved = ResolveCommand(facts, Searched);
    run.outcome = PlayerbotsAutoGearExec::Execute(inventory, run.resolved.plan);
    return run;
}

void TestStageCaps()
{
    // Stage 0 sender at level 60 uses the first-stage-after-leveling average; a high sample keeps 66.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(0);
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran && run.resolved.plan.cap == 66, "stage 0 plain autogear runs at cap 66");
        Check(inventory.MaxEquippedNewItemLevel() == 66, "stage 0 equips 66, never 67");
        Check(run.outcome.capHeld && run.outcome.revoked == 0, "stage 0 cap held without revocation");
    }
    // Stage 1 after Ragnaros: 78, never 79.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(1);
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran && run.resolved.plan.cap == 78, "stage 1 autogear runs at cap 78");
        Check(inventory.MaxEquippedNewItemLevel() == 78, "stage 1 equips 78, never 79");
    }
}

void TestCommandForms()
{
    struct FormCase
    {
        bool bis;
        char const* argument;
        CommandForm form;
        bool runs;
        std::uint32_t cap;
        char const* name;
    };
    // Stage 1 (cap 78), sender average 90, random bot.
    FormCase const cases[] = {
        {false, "", CommandForm::Plain, true, 78, "autogear"},
        {false, "reset", CommandForm::Reset, true, 78, "autogear reset"},
        {false, "match", CommandForm::Match, true, 78, "autogear match (master avg 90 > cap)"},
        {false, "blue", CommandForm::Quality, true, 78, "autogear blue"},
        {false, "70", CommandForm::Numeric, false, 0, "autogear 70 refused"},
        {false, "200", CommandForm::Numeric, false, 0, "autogear 200 refused"},
        {false, "reset 200", CommandForm::Reset, false, 0, "autogear reset 200 refused"},
        {true, "", CommandForm::Bis, true, 78, "autogear bis"},
        {true, "70", CommandForm::BisNumeric, false, 0, "autogear bis 70 refused"},
        {true, "300", CommandForm::BisNumeric, false, 0, "autogear bis 300 refused"},
        {false, "3", CommandForm::Plain, false, 0, "autogear 3 is quality-like and rejected"},
        {false, "nonsense", CommandForm::Plain, false, 0, "garbage argument rejected"},
        {false, "-5", CommandForm::Plain, false, 0, "negative argument rejected"},
        {false, "0", CommandForm::Plain, false, 0, "typed zero rejected"},
    };
    for (FormCase const& c : cases)
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(1);
        facts.bis = c.bis;
        facts.argument = c.argument;
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran == c.runs, std::string(c.name) + ": runs as expected");
        if (!c.runs)
        {
            Check(inventory.Untouched(), std::string(c.name) + ": inventory untouched");
            continue;
        }
        Check(run.resolved.decision.form == c.form, std::string(c.name) + ": form");
        Check(run.resolved.plan.cap == c.cap, std::string(c.name) + ": cap");
        Check(inventory.lastFactoryCap == c.cap, std::string(c.name) + ": factory search bounded by cap");
        Check(inventory.MaxEquippedNewItemLevel() <= c.cap, std::string(c.name) + ": no new item above cap");
        Check(run.resolved.plan.bisOverlay == c.bis, std::string(c.name) + ": BiS overlay only for BiS");
        Check(inventory.originalsDestroyed == 0, std::string(c.name) + ": no original destroyed");
    }
}

void TestConfigCapInteraction()
{
    struct ScoreCase
    {
        std::uint8_t stage;
        std::uint32_t scoreLimit;
        std::uint32_t expected;
    };
    ScoreCase const cases[] = {{0, 0, 66},  {0, 60, 60}, {0, 66, 66}, {0, 200, 66},
                               {1, 70, 70}, {1, 78, 78}, {1, 79, 78}};
    for (ScoreCase const& c : cases)
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(c.stage);
        facts.scoreLimit = c.scoreLimit;
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran && run.resolved.plan.cap == c.expected,
              "stage " + std::to_string(c.stage) + " score limit " + std::to_string(c.scoreLimit) +
                  " gives the stricter cap " + std::to_string(c.expected));
    }
}

void TestFailClosed()
{
    // Unknown IP context (no provider, two providers, no IP module) never means unlimited.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(1);
        facts.progressionKnown = false;
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::NotVerified && inventory.Untouched(),
              "missing IP progression preserves gear");
    }
    // Stage 11 is disabled in IP and has no cap.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(11);
        facts.senderLevel = 70;
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && inventory.Untouched(), "disabled stage 11 preserves gear");
    }
    // Stage above the supported table.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(19);
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && inventory.Untouched(), "unsupported stage 19 preserves gear");
    }
    // Effective stage above raw stage is inconsistent.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(1);
        facts.effectiveStage = 2;
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && inventory.Untouched(), "effective stage above raw preserves gear");
    }
    // Sender equipment sample incomplete: leveling needs it, so preserve.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(0);
        facts.senderLevel = 40;
        facts.senderSlotsComplete = false;
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && inventory.Untouched(), "leveling sender without a sample preserves gear");
    }
    // Command disabled in config.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(1);
        facts.commandEnabled = false;
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::Rejected && inventory.Untouched(),
              "disabled command rejected");
    }
    // BiS needs epic quality limit and a PvE spec.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(1);
        facts.bis = true;
        facts.qualityLimit = 3;
        Check(!Execute(facts, inventory).outcome.ran && inventory.Untouched(), "BiS below epic quality rejected");
        facts.qualityLimit = 4;
        facts.bisPvpSpec = true;
        Check(!Execute(facts, inventory).outcome.ran && inventory.Untouched(), "BiS for a PvP spec rejected");
    }
}

void TestLevelingSender()
{
    // Level 40 commander at stage 0: cap is the fixed-denominator average of counted slots.
    FakeInventory inventory = StandardInventory();
    CommandFacts facts = MaxLevelSender(0, 0);
    facts.senderLevel = 40;
    std::uint32_t counted = 0;
    for (std::uint8_t slot = 0; slot < EquipmentSlots; ++slot)
        if (IsCombatSlot(slot) && Searched(40, slot))
            ++counted;
    // Fill only half of the counted slots at 60: empty slots count as zero.
    std::uint32_t filled = 0;
    for (std::uint8_t slot = 0; slot < EquipmentSlots && filled < counted / 2; ++slot)
        if (IsCombatSlot(slot) && Searched(40, slot))
        {
            facts.senderSlots[slot] = 60;
            ++filled;
        }
    std::uint32_t const expected = 60 * filled / counted;
    Run const run = Execute(facts, inventory);
    Check(run.outcome.ran && run.resolved.plan.cap == expected,
          "leveling cap is the fixed average " + std::to_string(expected) + ", empty slots lower it");
    Check(inventory.MaxEquippedNewItemLevel() <= expected, "leveling bot gets nothing above the fixed average");
}

void TestPopulation()
{
    // Alt bot: every AutoGear command refuses, irrespective of legacy config.
    {
        FakeInventory inventory = StandardInventory();
        inventory.Equip(0, 900, 92);  // alt's own over-cap helm
        CommandFacts facts = MaxLevelSender(1);
        facts.randomBot = false;
        facts.randomAccount = false;
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::Rejected && inventory.Untouched(),
              "alt bot plain command refuses before factory or any gear change");
        Check(inventory.equipped[0].entry == 900, "alt bot helm untouched");
    }
    {
        FakeInventory inventory = StandardInventory();
        inventory.Equip(0, 900, 60);
        CommandFacts facts = MaxLevelSender(1);
        facts.randomBot = false;
        facts.randomAccount = false;
        facts.argument = "reset";
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::Rejected && inventory.Untouched(),
              "alt bot reset refused without touching gear");
    }
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(1);
        facts.randomBot = false;
        facts.randomAccount = false;
        facts.altCommandAllowed = false;
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::Rejected && inventory.Untouched(),
              "alt bot refused when AutoGearCommandAltBots is off");
    }
    // Both identity signals must agree; neither mismatch may reach the factory.
    for (bool randomBot : {false, true})
    for (bool randomAccount : {false, true})
    {
        Check(PlayerbotsAutoGearSelection::IsConfirmedRandomBot(randomBot, randomAccount) ==
                  (randomBot && randomAccount), "legacy random identity truth table");
        if (randomBot == randomAccount)
            continue;
        FakeInventory inventory = StandardInventory();
        inventory.Equip(0, 900, 92);
        CommandFacts facts = MaxLevelSender(1);
        facts.randomBot = randomBot;
        facts.randomAccount = randomAccount;
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && inventory.Untouched() && inventory.factoryRuns == 0 &&
                  inventory.bisRuns == 0 && inventory.finisherRuns == 0,
              "both mismatched random identity shapes preserve gear");
    }
}

void TestRandomBotStrip()
{
    // Over-cap original goes to bags; factory fills the slot within the cap; nothing destroyed.
    {
        FakeInventory inventory = StandardInventory();
        inventory.Equip(0, 900, 92);
        inventory.Equip(4, 901, 60);
        Run const run = Execute(MaxLevelSender(0), inventory);
        Check(run.outcome.ran && run.outcome.stripped == 1, "random bot over-cap helm stripped");
        Check(inventory.equipped[0].itemLevel == 66, "helm slot refilled at cap 66");
        Check(inventory.OwnedOriginalsStillCarried() == 2 && inventory.originalsDestroyed == 0,
              "every original still owned");
    }
    // No legal candidate: the over-cap slot stays visibly empty.
    {
        FakeInventory inventory = StandardInventory();
        inventory.catalog = {{105, 92}};
        inventory.Equip(0, 900, 92);
        Run const run = Execute(MaxLevelSender(0), inventory);
        Check(run.outcome.ran && !inventory.equipped[0].guid, "no legal item leaves the random bot unequipped");
        Check(inventory.OwnedOriginalsStillCarried() == 1, "stripped helm is in the bags");
    }
    // Reset strips every combat item first, then gears non-incrementally.
    {
        FakeInventory inventory = StandardInventory();
        inventory.Equip(0, 900, 60);
        inventory.Equip(4, 901, 60);
        inventory.Equip(SlotBody, 902, 1);
        CommandFacts facts = MaxLevelSender(1);
        facts.argument = "reset";
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran && run.outcome.stripped == 2 && !inventory.lastIncremental,
              "reset strips combat slots and gears from scratch");
        Check(inventory.equipped[SlotBody].entry == 902, "shirt is never stripped");
        Check(inventory.OwnedOriginalsStillCarried() == 3, "reset destroys nothing");
    }
}

void TestFailureInjection()
{
    // Bags too full for the planned strip: nothing changes.
    {
        FakeInventory inventory = StandardInventory();
        inventory.Equip(0, 900, 60);
        inventory.Equip(4, 901, 60);
        inventory.bagCapacity = 1;
        CommandFacts facts = MaxLevelSender(1);
        facts.argument = "reset";
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::BagsFull, "full bags refuse reset");
        Check(inventory.Untouched() && inventory.equipped[0].entry == 900, "full bags leave gear equipped");
    }
    // Factory creates an over-cap item: it is revoked, originals untouched.
    {
        FakeInventory inventory = StandardInventory();
        inventory.factoryIgnoresCap = true;
        inventory.Equip(4, 901, 60);
        Run const run = Execute(MaxLevelSender(0), inventory);
        Check(run.outcome.ran && run.outcome.revoked > 0 && run.outcome.capHeld,
              "over-cap item created by the command is revoked");
        Check(inventory.MaxEquippedNewItemLevel() <= 66 && inventory.originalsDestroyed == 0,
              "revocation only touches created items");
    }
    // Revocation itself fails: reported as a broken cap, never as success.
    {
        FakeInventory inventory = StandardInventory();
        inventory.factoryIgnoresCap = true;
        inventory.failDestroy = true;
        Run const run = Execute(MaxLevelSender(0), inventory);
        Check(run.outcome.ran && !run.outcome.capHeld, "failed revocation reports the cap as broken");
    }
    // BiS equip fails: the previous item goes back on.
    {
        FakeInventory inventory = StandardInventory();
        inventory.catalog = {{101, 50}};
        inventory.bisTable[0] = {777, 70};
        inventory.failBisEquip = true;
        CommandFacts facts = MaxLevelSender(1);
        facts.bis = true;
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran && inventory.equipped[0].entry == 101, "failed BiS equip restores the factory pick");
    }
    // BiS rows outside the command limits or combat slots leave equipment alone.
    {
        FakeInventory inventory = StandardInventory();
        inventory.catalog = {{101, 50}};
        inventory.bisTable[0] = {777, 79};
        inventory.bisTable[4] = {778, 78};
        inventory.bisTable[1] = {779, 78, PlayerbotsAutoGearSelection::QualityLegendary};
        inventory.bisTable[SlotBody] = {780, 78};
        inventory.bisTable[SlotTabard] = {781, 78};
        inventory.bisTable[EquipmentSlots] = {782, 78};
        inventory.Equip(SlotBody, 783, 1);
        inventory.Equip(SlotTabard, 784, 1);
        std::uint64_t const shirt = inventory.equipped[SlotBody].guid;
        std::uint64_t const tabard = inventory.equipped[SlotTabard].guid;
        CommandFacts facts = MaxLevelSender(1);
        facts.bis = true;
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran && inventory.equipped[0].entry == 101 && inventory.equipped[4].entry == 778,
              "BiS rows at the item-level and quality ceilings equip while over-level rows keep the factory pick");
        Check(inventory.equipped[1].entry == 101, "over-quality BiS rows keep the factory pick");
        Check(inventory.equipped[SlotBody].guid == shirt && inventory.equipped[SlotTabard].guid == tabard,
              "cosmetic BiS rows leave the original shirt and tabard equipped");
        Check(!AllowsBisCandidate(EquipmentSlots, 78, PlayerbotsAutoGearSelection::QualityEpic,
                                  run.resolved.plan.cap, run.resolved.plan.quality),
              "out-of-range BiS slots are rejected before looking up equipment");
    }
}

void TestStarterLevelSelection()
{
    constexpr std::uint8_t shoulders = 2;
    constexpr std::uint8_t chest = 4;
    constexpr std::uint8_t mainHand = 15;
    constexpr std::uint32_t normal = 1;
    for (std::uint32_t level : {1u, 4u, 5u})
    {
        FakeInventory inventory;
        inventory.botLevel = level;
        inventory.Equip(SlotBody, 801, 1);
        inventory.Equip(SlotTabard, 802, 1);
        inventory.bags.emplace(0, ItemFact{803, 803, 1});
        Snapshot const before = inventory.Capture();
        inventory.catalog = {
            {804, 10, normal, 0},
            {805, 9, normal, 1},
            {806, 12, normal, 6},
            {807, 14, PlayerbotsAutoGearSelection::QualityLegendary, 1},
            {808, 16, normal, 1, false},
            {809, 18, normal, 1, true, false},
            {810, 67, normal, 1},
        };
        Run const run = Execute(MaxLevelSender(0), inventory);
        Check(run.outcome.Succeeded() && inventory.equipped[chest].entry == (level < 5 ? 804u : 805u),
              "starter factory fills an empty combat slot with the best eligible candidate");
        Check(level == 5 ? inventory.equipped[shoulders].entry == 805 :
                           !inventory.equipped[shoulders].guid && run.outcome.newItems == 6,
              "starter factory searches six slots below five and opens shoulders at five");
        Check(inventory.equipped[SlotBody].guid == before.equipped[SlotBody].guid &&
              inventory.equipped[SlotTabard].guid == before.equipped[SlotTabard].guid &&
              inventory.bags.at(0).guid == 803 && run.outcome.ownedMissing == 0,
              "starter factory preserves cosmetics and carry inventory");

        FakeInventory bis;
        bis.botLevel = level;
        bis.bisTable = {
            {chest, {811, 10, normal, 0}},
            {shoulders, {812, 10, normal, 1}},
            {mainHand, {813, 10, normal, 6}},
            {SlotOffHand, {814, 10, normal, 1, false}},
            {SlotBody, {815, 10, normal, 1}},
        };
        CommandFacts facts = MaxLevelSender(0);
        facts.bis = true;
        Run const overlay = Execute(facts, bis);
        Check(overlay.outcome.Succeeded() && bis.equipped[chest].entry == 811,
              "starter BiS fills an empty allowed slot");
        Check((bis.equipped[shoulders].entry == 812) == (level == 5) &&
              !bis.equipped[mainHand].guid && !bis.equipped[SlotOffHand].guid && !bis.equipped[SlotBody].guid,
              "starter BiS skips closed slots and unusable or inaccessible items");
    }
}

void TestStageTransition()
{
    // Same random bot: stage 0 gear, then the commander kills Ragnaros.
    FakeInventory inventory = StandardInventory();
    inventory.bagCapacity = 64;
    Run const first = Execute(MaxLevelSender(0), inventory);
    Check(first.outcome.ran && inventory.MaxEquippedNewItemLevel() == 66, "stage 0 gearing");
    Run const second = Execute(MaxLevelSender(1), inventory);
    Check(second.outcome.ran && inventory.MaxEquippedNewItemLevel() == 78, "stage 1 upgrades to 78");
    // A lower commander stage strips the over-cap items from this random bot into its bags.
    Run const third = Execute(MaxLevelSender(0), inventory);
    Check(third.outcome.ran && third.outcome.stripped > 0, "lower commander stage strips over-cap random bot gear");
    for (std::uint8_t slot = 0; slot < EquipmentSlots; ++slot)
        Check(!IsCombatSlot(slot) || inventory.equipped[slot].itemLevel <= 66,
              "slot " + std::to_string(slot) + " is within the stage 0 cap");

    // The same downgrade with bags already full of the replaced gear preserves instead.
    FakeInventory full = StandardInventory();
    Execute(MaxLevelSender(0), full);
    Execute(MaxLevelSender(1), full);
    Run const blocked = Execute(MaxLevelSender(0), full);
    Check(!blocked.outcome.ran && blocked.outcome.refusal == Refusal::BagsFull,
          "downgrade strip with full bags is refused, gear stays");
}

// Owner rules for a max-level commander (18 Nov 2026): Vanilla stages 1-7 cap normal forms at
// min(equipped average, stage cap); TBC/Wrath also bound the average by the worn raid tier, which is
// the era's lowest tier without verified item sources. BiS keeps the stage cap.
void TestMaxLevelAverageRule()
{
    struct Case
    {
        std::uint8_t stage;
        std::uint32_t level;
        std::uint32_t average;
        bool bis;
        std::uint32_t expected;
        char const* name;
    };
    Case const cases[] = {
        {1, 60, 70, false, 70, "stage 1, average 70: capped at 70, not 78"},
        {1, 60, 90, false, 78, "stage 1, average 90: stage cap 78"},
        {3, 60, 80, false, 80, "stage 3, average 80 below cap 83"},
        {7, 60, 95, false, 92, "stage 7, average 95: stage cap 92"},
        {1, 60, 70, true, 78, "stage 1 BiS keeps the stage cap"},
        {10, 70, 150, false, 125, "TBC stage 10 without item sources: T4 floor 125, not 141"},
        {10, 70, 110, false, 110, "TBC stage 10, average 110 below the floor"},
        {13, 80, 240, false, 213, "Wrath stage 13 without item sources: T7 10-man floor 213, not 226"},
    };
    for (Case const& c : cases)
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(c.stage, c.average);
        facts.senderLevel = c.level;
        facts.bis = c.bis;
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran && run.resolved.plan.cap == c.expected,
              std::string(c.name) + " (got " + std::to_string(run.resolved.plan.cap) + ")");
    }
    // The average needs a verified sample; without one the command preserves.
    FakeInventory inventory = StandardInventory();
    CommandFacts facts = MaxLevelSender(1, 70);
    facts.senderSlotsComplete = false;
    Run const run = Execute(facts, inventory);
    Check(!run.outcome.ran && inventory.Untouched(), "stage 1 max-level commander without a sample preserves");
}

// C1-B: a G7 source index built from world rows, bound to the commander's exact capture, lifts a
// TBC/Wrath max-level cap from the era floor to the raid tier the commander really wears.
void TestSourceIndexTierLift()
{
    namespace G7 = PlayerbotsAutoGearMasterSource;
    // Boss 9100 in Serpentshrine (map 548, normal) drops three items: Tier 5, 25-man.
    std::vector<G7::CreatureTemplateRow> const creatures = {{9100, {}, 9100}};
    std::vector<G7::SpawnRow> const spawns = {{9100, 548, 1}};
    std::vector<G7::LootRow> const loot = {{9100, 30001, 0}, {9100, 30002, 0}, {9100, 30003, 0}};
    G7::WorldRows rows;
    rows.creatures = creatures;
    rows.creatureSpawns = spawns;
    rows.creatureLoot = loot;
    G7::SourceIndex const index = G7::SourceIndex::Build(rows);
    Check(index.RaidEntries() == 3, "three Serpentshrine drops are raid-sourced");

    // Level-70 commander at stage 10 (cap 141): every combat slot is item level 140, three of them
    // the Serpentshrine pieces.
    G7::CapturedEquipment capture;
    capture.guid = 77;
    capture.session = 5;
    capture.revision = 9;
    std::uint32_t raidEntry = 30001;
    for (std::uint8_t slot = 0; slot < EquipmentSlots; ++slot)
    {
        if (!IsCombatSlot(slot))
            continue;
        std::uint32_t const entry = raidEntry <= 30003 ? raidEntry++ : 40000 + slot;
        capture.slots[slot] = {1000u + slot, entry, 140, 4, 0, 0};
    }
    auto resolve = [&](G7::BoundMasterSources const& bound, bool useFacts)
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = MaxLevelSender(10, 140);
        facts.senderLevel = 70;
        if (useFacts)
        {
            facts.tierSnapshot = bound.sample.Snapshot();
            facts.tierFacts = bound.Facts();
        }
        return Execute(facts, inventory);
    };
    G7::BoundMasterSources const bound = G7::BindMasterSources(index, capture);
    Check(bound.Bound(), "the capture binds to the index");
    Run const lifted = resolve(bound, true);
    Check(lifted.outcome.ran && lifted.resolved.plan.cap == 140,
          "bound Tier 5 pieces lift the cap to min(140 average, 141 tier) (got " +
              std::to_string(lifted.resolved.plan.cap) + ")");
    Check(resolve(bound, false).resolved.plan.cap == 125, "without facts the cap stays at the T4 floor 125");

    // A later capture (the commander changed gear) makes the old facts stale: no lift.
    G7::CapturedEquipment later = capture;
    later.revision = 10;
    G7::BoundMasterSources const stale = bound;
    FakeInventory inventory = StandardInventory();
    CommandFacts facts = MaxLevelSender(10, 140);
    facts.senderLevel = 70;
    facts.tierSnapshot = bound.sample.Snapshot();
    facts.tierFacts = stale.FreshFacts(later);
    Check(Execute(facts, inventory).resolved.plan.cap == 125, "stale capture facts give no lift");

    // Only one raid piece is not enough evidence of a worn tier.
    G7::CapturedEquipment single = capture;
    for (std::uint8_t slot = 0; slot < EquipmentSlots; ++slot)
        if (single.slots[slot].entry == 30002 || single.slots[slot].entry == 30003)
            single.slots[slot].entry = 41000 + slot;
    G7::BoundMasterSources const one = G7::BindMasterSources(index, single);
    Check(resolve(one, true).resolved.plan.cap == 125, "a single raid piece stays at the floor");

    // An index that was never built binds nothing.
    G7::SourceIndex const empty;
    Check(!G7::BindMasterSources(empty, capture).Bound(), "an unbuilt index never binds");
}

// The planner is the last boundary before mutation; check it without the route in front.
void TestPlannerDirect()
{
    PlanInput input;
    input.sourcesAvailable = true;
    input.capVerified = true;
    input.cap = 78;
    input.populationKnown = true;
    input.population = Population::RandomBot;
    Check(PlanExecution(input).Runs(), "verified cap and random bot runs");
    input.cap = 0;
    Check(!PlanExecution(input).Runs(), "a verified zero cap is never unlimited");
    input.cap = 78;
    input.capVerified = false;
    Check(!PlanExecution(input).Runs(), "unverified cap preserves");
    input.capVerified = true;
    for (Population population : {Population::Unknown, Population::AddClass})
    {
        input.population = population;
        Check(PlanExecution(input).refusal == Refusal::UnknownPopulation, "unknown/AddClass population preserves");
    }
    input.population = Population::RandomBot;
    input.populationKnown = false;
    Check(PlanExecution(input).refusal == Refusal::UnknownPopulation, "unproven population preserves");
    input.populationKnown = true;
    input.routeRejected = true;
    Check(PlanExecution(input).refusal == Refusal::Rejected, "route rejection wins");
    FakeInventory inventory = StandardInventory();
    Check(!PlayerbotsAutoGearExec::Execute(inventory, PlanExecution(input)).ran && inventory.Untouched(),
          "a refused plan never touches the inventory");
}

// Playerbots.AutoGearIPCap.* config can only tighten the approved table.
void TestConfigTables()
{
    auto withConfig = [](std::uint8_t stage, std::array<std::uint32_t, 19> caps, std::array<std::uint32_t, 3> eras)
    {
        CommandFacts facts = MaxLevelSender(stage);
        facts.useConfigCaps = true;
        facts.configCompletionCaps = caps;
        facts.configEraCeilings = eras;
        return facts;
    };
    std::array<std::uint32_t, 19> const dist = {66,  78, 78,  83,  83,  83,  88,  92,  125, 125,
                                                141, 0,  156, 226, 226, 245, 258, 284, 284};
    std::array<std::uint32_t, 3> const distEras = {92, 164, 284};
    // conf.dist values match the approved table: stage 0 and 1 unchanged.
    {
        FakeInventory inventory = StandardInventory();
        Run const run = Execute(withConfig(1, dist, distEras), inventory);
        Check(run.outcome.ran && run.resolved.plan.cap == 78, "conf.dist table keeps stage 1 at 78");
        Check(run.resolved.request.policy == nullptr, "resolved request holds no pointer to the local policy");
    }
    // Lower config wins.
    {
        std::array<std::uint32_t, 19> lower = dist;
        lower[0] = 60;
        FakeInventory inventory = StandardInventory();
        Run const run = Execute(withConfig(0, lower, distEras), inventory);
        Check(run.outcome.ran && run.resolved.plan.cap == 60, "lower configured stage cap applies");
    }
    // Higher config never raises.
    {
        std::array<std::uint32_t, 19> higher = dist;
        higher[0] = 200;
        FakeInventory inventory = StandardInventory();
        Run const run = Execute(withConfig(0, higher, {200, 200, 300}), inventory);
        Check(run.outcome.ran && run.resolved.plan.cap == 66, "higher configured cap cannot raise 66");
    }
    // The C++ fallback when the owner's config lacks the key: only stages 0 and 1 are set.
    {
        std::array<std::uint32_t, 19> fallback{66, 78};
        FakeInventory inventory = StandardInventory();
        Check(Execute(withConfig(1, fallback, {78, 0, 0}), inventory).outcome.ran, "fallback table still runs stage 1");
        FakeInventory later = StandardInventory();
        Run const run = Execute(withConfig(2, fallback, {78, 0, 0}), later);
        Check(!run.outcome.ran && later.Untouched(), "fallback table refuses unconfirmed stage 2");
    }
    // A zero era ceiling refuses that era.
    {
        FakeInventory inventory = StandardInventory();
        CommandFacts facts = withConfig(9, dist, {92, 0, 284});
        facts.senderLevel = 70;
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && inventory.Untouched(), "zero TBC era ceiling refuses TBC stages");
    }
    Check(Tighter(66, 0) == 0 && Tighter(0, 66) == 0 && Tighter(66, 60) == 60 && Tighter(66, 70) == 66,
          "Tighter is min with zero refusing");
}

void TestBagAccounting()
{
    // Strip followed by incremental replacement never needs more bag slots than were checked.
    FakeInventory inventory = StandardInventory();
    for (std::uint8_t slot = 0; slot < EquipmentSlots; ++slot)
        if (IsCombatSlot(slot))
            inventory.Equip(slot, 800 + slot, 92);
    inventory.bagCapacity = 17;
    Run const run = Execute(MaxLevelSender(1), inventory);
    Check(run.outcome.ran && run.outcome.stripped == 17, "all 17 over-cap combat items stripped");
    Check(inventory.OwnedOriginalsStillCarried() == 17, "all 17 originals are in the bags");
}

// Three equipped originals (head, chest, off-hand) on a random bot, reset form: everything is stripped.
FakeInventory ThreeOriginals(std::uint32_t capacity = 16)
{
    FakeInventory inventory = StandardInventory();
    inventory.bagCapacity = capacity;
    inventory.Equip(0, 900, 60);
    inventory.Equip(4, 901, 60);
    inventory.Equip(SlotOffHand, 902, 60);
    return inventory;
}

CommandFacts ResetFacts()
{
    CommandFacts facts = MaxLevelSender(1);
    facts.argument = "reset";
    return facts;
}

bool SameEquipped(FakeInventory const& inventory, std::array<ItemFact, EquipmentSlots> const& before)
{
    for (std::uint8_t slot = 0; slot < EquipmentSlots; ++slot)
        if (inventory.equipped[slot].guid != before[slot].guid)
            return false;
    return true;
}

// CS01 #52 7118592534 / gate A04: a multi-item strip is all-or-nothing at every failure position.
void TestStripFailurePositions()
{
    for (MoveFault fault :
         {MoveFault::ReturnFalse, MoveFault::Throw, MoveFault::MoveThenThrow, MoveFault::ClaimWithoutMove})
        for (int position = 0; position < 3; ++position)
        {
            std::string const name =
                "fault " + std::to_string(static_cast<int>(fault)) + " at move " + std::to_string(position);
            FakeInventory inventory = ThreeOriginals();
            auto const before = inventory.equipped;
            inventory.failStripMove = position;
            inventory.fault = fault;
            Run const run = Execute(ResetFacts(), inventory);
            // Once a move was attempted the runner reports a proven rollback, even if nothing moved.
            Check(!run.outcome.ran && run.outcome.refusal == Refusal::StripRestored && !run.outcome.Succeeded(),
                  name + ": refused and rolled back");
            Check(SameEquipped(inventory, before) && inventory.bags.empty(),
                  name + ": every original is back in its own slot");
            Check(inventory.factoryRuns == 0 && inventory.bisRuns == 0 && inventory.finisherRuns == 0,
                  name + ": no gearing after a failed strip");
            Check(inventory.OwnedOriginalsStillCarried() == 3 && inventory.destroyed == 0,
                  name + ": nothing lost or destroyed");
        }
    // The rollback itself fails: reported as recovery, items stay owned, nothing is destroyed.
    for (int position = 1; position < 3; ++position)
    {
        FakeInventory inventory = ThreeOriginals();
        inventory.failStripMove = position;
        inventory.failRollback = true;
        Run const run = Execute(ResetFacts(), inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::RecoveryRequired,
              "failed rollback at move " + std::to_string(position) + " needs recovery");
        Check(inventory.factoryRuns == 0 && inventory.OwnedOriginalsStillCarried() == 3 && inventory.destroyed == 0,
              "failed rollback at move " + std::to_string(position) + " still loses nothing");
    }
    // The bot leaves the world mid-strip: no restore may run without the bot context.
    {
        FakeInventory inventory = ThreeOriginals();
        inventory.loseContextAtMove = 1;
        Run const run = Execute(ResetFacts(), inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::RecoveryRequired,
              "lost bot context mid-strip needs recovery");
        Check(inventory.factoryRuns == 0 && inventory.OwnedOriginalsStillCarried() == 3,
              "lost bot context loses nothing");
    }
    // Same slot, different item (GUID changed) before the second move: detected, first move undone.
    {
        FakeInventory inventory = ThreeOriginals();
        inventory.replaceBeforeMove = 1;
        Run const run = Execute(ResetFacts(), inventory);
        // The runner undoes its own move but cannot prove the original state: another actor changed
        // a planned slot, so it reports recovery instead of a rollback.
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::RecoveryRequired,
              "a replaced item in a planned slot is detected and reported for recovery");
        Check(inventory.equipped[SlotOffHand].entry == 902, "replaced item: the first move was undone");
        Check(inventory.factoryRuns == 0 && inventory.OwnedOriginalsStillCarried() == 3,
              "replaced item: the originals are all still owned");
    }
    // Exact planning finds no room (bag became full or a destination is not empty).
    {
        FakeInventory inventory = ThreeOriginals();
        auto const before = inventory.equipped;
        inventory.stripNoSpace = true;
        Run const run = Execute(ResetFacts(), inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::BagsFull && SameEquipped(inventory, before) &&
                  inventory.moves == 0,
              "no exact destination: bags full, nothing moved");
    }
    // Planning refused (stale facts, script hook): nothing moved.
    {
        FakeInventory inventory = ThreeOriginals();
        auto const before = inventory.equipped;
        inventory.stripRefuses = true;
        Run const run = Execute(ResetFacts(), inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::StripRefused && SameEquipped(inventory, before) &&
                  inventory.moves == 0,
              "refused plan: nothing moved");
    }
    // Exactly enough bag slots: the strip succeeds and every item has its own slot.
    {
        FakeInventory inventory = ThreeOriginals(3);
        Run const run = Execute(ResetFacts(), inventory);
        Check(run.outcome.ran && run.outcome.stripped == 3 && inventory.stripCalls == 1,
              "three items into exactly three bag slots in one strip");
        Check(inventory.OwnedOriginalsStillCarried() == 3, "exact fit keeps every original");
    }
    // One slot short: refused before any move.
    {
        FakeInventory inventory = ThreeOriginals(2);
        Run const run = Execute(ResetFacts(), inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::BagsFull && inventory.moves == 0 &&
                  inventory.stripCalls == 0,
              "one bag slot short refuses before the strip");
    }
}

// Grok F1 (#52 7130945923): a script hook that changes the inventory or the bot's context while the
// strip is planned or validated is never reported as "nothing changed", even though nothing of ours moved.
void TestPlanHookChanges()
{
    struct Case
    {
        PlanHook hook;
        char const* name;
    };
    for (Case const c : {Case{PlanHook::AddsItem, "hook adds an item, plan still valid"},
                         Case{PlanHook::TakesPlanned, "hook takes a planned item"},
                         Case{PlanHook::Logout, "hook starts a logout"},
                         Case{PlanHook::TakesAndBlocks, "hook takes an item and the plan is refused"}})
    {
        FakeInventory inventory = ThreeOriginals();
        inventory.planHook = c.hook;
        Run const run = Execute(ResetFacts(), inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::RecoveryRequired && !run.outcome.Succeeded(),
              std::string(c.name) + ": recovery, not refused");
        Check(inventory.forwardMoves == 0 && inventory.factoryRuns == 0 && inventory.destroyed == 0,
              std::string(c.name) + ": nothing of ours moved, no gearing");
    }
    // A hook that changes nothing keeps the truthful refusal.
    {
        FakeInventory inventory = ThreeOriginals();
        inventory.stripRefuses = true;
        Run const run = Execute(ResetFacts(), inventory);
        Check(run.outcome.refusal == Refusal::StripRefused, "unchanged inventory keeps the plain refusal");
    }
    // A hook change during a BiS swap's one-slot strip stops the run as a recovery.
    {
        FakeInventory inventory = StandardInventory();
        inventory.catalog = {{101, 50}};
        inventory.bisTable[0] = {777, 70};
        inventory.planHook = PlanHook::AddsItem;
        CommandFacts facts = MaxLevelSender(1);
        facts.bis = true;
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran && run.outcome.refusal == Refusal::RecoveryRequired && !run.outcome.Succeeded(),
              "BiS one-slot strip with a hook change stops the run as a recovery");
        Check(inventory.equipped[0].entry == 101 && inventory.finisherRuns == 0,
              "BiS hook change: the factory pick stays and no finishers run");
    }
}

// Gate A06: success is reported only when it is true; owned items never leave silently.
void TestOutcomeTruthfulness()
{
    {
        FakeInventory inventory = ThreeOriginals();
        Run const run = Execute(ResetFacts(), inventory);
        Check(run.outcome.Succeeded(), "a clean reset succeeds");
    }
    // The factory loses an original (Core's off-hand mail path): recovery, not success.
    {
        FakeInventory inventory = StandardInventory();
        inventory.Equip(SlotOffHand, 902, 60);
        inventory.factoryMailsOriginal = true;
        Run const run = Execute(MaxLevelSender(1), inventory);
        Check(run.outcome.ran && run.outcome.ownedMissing == 1 && run.outcome.refusal == Refusal::RecoveryRequired &&
                  !run.outcome.Succeeded(),
              "an original that left the inventory is reported, never success");
    }
    // A BiS restore failure leaves the replaced item in the bags and stops the finishers.
    {
        FakeInventory inventory = StandardInventory();
        inventory.catalog = {{101, 50}};
        inventory.bisTable[0] = {777, 70};
        inventory.failBisEquip = true;
        inventory.failBisRestore = true;
        CommandFacts facts = MaxLevelSender(1);
        facts.bis = true;
        Run const run = Execute(facts, inventory);
        Check(run.outcome.ran && run.outcome.bisRestoreFailed && run.outcome.refusal == Refusal::RecoveryRequired &&
                  !run.outcome.Succeeded(),
              "a failed BiS restore needs recovery");
        Check(inventory.finisherRuns == 0, "no finishers after a failed BiS restore");
        bool inBags = false;
        for (auto const& [index, item] : inventory.bags)
            inBags = inBags || item.entry == 101;
        Check(inBags, "the replaced factory item is still in the bags");
    }
    // Cap broken (revocation failed): ran, but not success.
    {
        FakeInventory inventory = StandardInventory();
        inventory.factoryIgnoresCap = true;
        inventory.failDestroy = true;
        Run const run = Execute(MaxLevelSender(0), inventory);
        Check(run.outcome.ran && run.outcome.refusal == Refusal::None && !run.outcome.capHeld &&
                  !run.outcome.Succeeded(),
              "a broken cap is never reported as success");
    }
}

// Gate A07: alt bots are excluded from all AutoGear command forms.
void TestAltBotIsolation()
{
    for (bool allowed : {false, true})
    for (bool bis : {false, true})
    for (char const* argument : {"", "match", "blue", "70", "reset", "reset 70"})
    {
        FakeInventory inventory = StandardInventory();
        inventory.Equip(0, 900, 92);
        inventory.Equip(4, 901, 60);
        inventory.Equip(SlotOffHand, 902, 120);
        auto const before = inventory.equipped;
        CommandFacts facts = MaxLevelSender(1);
        facts.randomBot = false;
        facts.randomAccount = false;
        facts.argument = argument;
        facts.bis = bis;
        facts.altCommandAllowed = allowed;
        Run const run = Execute(facts, inventory);
        std::string const name = std::string("alt bot autogear '") + argument + "'";
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::Rejected && inventory.Untouched(),
              name + ": no gearing with either historical config value");
        Check(inventory.equipped[0].guid == before[0].guid &&
                  inventory.equipped[SlotOffHand].guid == before[SlotOffHand].guid,
              name + ": over-cap gear stays in its own slots");
        Check(inventory.OwnedOriginalsStillCarried() == 3 && inventory.originalsDestroyed == 0 &&
                  run.outcome.ownedMissing == 0,
              name + ": nothing it owns is lost or destroyed");
        Check(inventory.factoryRuns == 0 && inventory.bisRuns == 0 && inventory.finisherRuns == 0,
              name + ": no factory, overlay or finishers");
    }
}
}  // namespace

// CS01 #52 Part 28: without the raid source index nothing changes, before any strip or gearing.
void TestSourcesUnavailable()
{
    for (bool reset : {false, true})
    {
        CommandFacts facts = MaxLevelSender(1);
        facts.argument = reset ? "reset" : "";
        facts.sourcesAvailable = false;
        FakeInventory inventory = StandardInventory();
        inventory.Equip(0, 900, 92);
        inventory.Equip(4, 901, 60);
        inventory.Equip(6, 903, 60);
        Run const run = Execute(facts, inventory);
        Check(!run.outcome.ran && run.outcome.refusal == Refusal::SourcesUnavailable,
              std::string("no index refuses ") + (reset ? "reset" : "plain"));
        Check(inventory.Untouched() && inventory.factoryRuns == 0 && inventory.OwnedOriginalsStillCarried() == 3,
              std::string("no index changes nothing (") + (reset ? "reset" : "plain") + ")");
    }
    // An unverified commander is still reported as unverified, not as a missing index.
    CommandFacts unknown = MaxLevelSender(1);
    unknown.progressionKnown = false;
    unknown.sourcesAvailable = false;
    FakeInventory inventory = StandardInventory();
    inventory.Equip(0, 900, 92);
    Check(Execute(unknown, inventory).outcome.refusal == Refusal::NotVerified,
          "unknown progression is reported before a missing index");
    // Alt bot reset is refused as before, also without an index.
    CommandFacts alt = MaxLevelSender(1);
    alt.argument = "reset";
    alt.randomBot = false;
    alt.randomAccount = false;
    alt.sourcesAvailable = false;
    FakeInventory altInventory = StandardInventory();
    altInventory.Equip(0, 900, 92);
    Check(Execute(alt, altInventory).outcome.refusal == Refusal::Rejected && altInventory.Untouched(),
          "alt bot reset stays refused without an index");
    // The plan itself: everything verified except the index.
    PlanInput input;
    input.capVerified = true;
    input.cap = 78;
    input.populationKnown = true;
    input.population = Population::RandomBot;
    Check(PlanExecution(input).refusal == Refusal::SourcesUnavailable, "PlanInput defaults to no index: refused");
    input.sourcesAvailable = true;
    Check(PlanExecution(input).Runs(), "with the index the same plan runs");
    input.population = Population::AltBot;
    for (bool reset : {false, true})
    {
        input.reset = reset;
        Check(PlanExecution(input).refusal == Refusal::Rejected, "direct alt plan cannot bypass the route");
    }
}

int main()
{
    TestStageCaps();
    TestCommandForms();
    TestConfigCapInteraction();
    TestFailClosed();
    TestLevelingSender();
    TestPopulation();
    TestRandomBotStrip();
    TestFailureInjection();
    TestStarterLevelSelection();
    TestStageTransition();
    TestBagAccounting();
    TestPlannerDirect();
    TestMaxLevelAverageRule();
    TestSourceIndexTierLift();
    TestConfigTables();
    TestSourcesUnavailable();
    TestStripFailurePositions();
    TestPlanHookChanges();
    TestOutcomeTruthfulness();
    TestAltBotIsolation();
    std::cout << "checks=" << g_checks << " failures=" << g_failures << "\n";
    return g_failures == 0 ? 0 : 1;
}
