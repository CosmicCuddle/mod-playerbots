/*
 * Standalone fixture for the GPLv2 mod-playerbots module.
 * The action bodies are extracted verbatim by run_pb64_autogear_integration.py.
 */

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using uint8 = std::uint8_t;
using uint16 = std::uint16_t;
using uint32 = std::uint32_t;
using int32 = std::int32_t;

#define CHECK(expr)                                         \
    do                                                      \
    {                                                       \
        if (!(expr))                                        \
        {                                                   \
            std::cerr << __LINE__ << ": " << #expr << '\n'; \
            std::exit(1);                                   \
        }                                                   \
    } while (false)

enum
{
    EQUIPMENT_SLOT_START = 0,
    EQUIPMENT_SLOT_BODY = 3,
    EQUIPMENT_SLOT_FINGER1 = 10,
    EQUIPMENT_SLOT_FINGER2,
    EQUIPMENT_SLOT_TRINKET1,
    EQUIPMENT_SLOT_TRINKET2,
    EQUIPMENT_SLOT_TABARD = 18,
    EQUIPMENT_SLOT_END,
    INVENTORY_SLOT_BAG_START = 19,
    INVENTORY_SLOT_BAG_END = 23,
    INVENTORY_SLOT_ITEM_START = 23,
    INVENTORY_SLOT_ITEM_END = 39,
    INVENTORY_SLOT_BAG_0 = 255,
    ITEM_QUALITY_NORMAL = 1,
    ITEM_QUALITY_EPIC = 4,
    MAX_ITEM_QUALITY = 8,
    TEAM_ALLIANCE = 0,
    CLASS_DRUID = 11,
    DRUID_TAB_FERAL = 1,
    ITEM_CLASS_WEAPON = 2,
    ITEM_CLASS_ARMOR = 4
};
enum InventoryResult
{
    EQUIP_ERR_OK,
    EQUIP_ERR_FAIL
};
enum ReputationRank
{
    REP_NEUTRAL = 4
};
struct FactionEntry
{
};

struct ReputationMgr
{
    static int32 ReputationRankToStanding(ReputationRank) { return 0; }
    void SetReputation(FactionEntry const*, int32) { ++writes; }
    unsigned writes = 0;
};

struct ItemTemplate
{
    uint32 ItemLevel = 42;
    uint32 Class = ITEM_CLASS_ARMOR;
    uint32 RequiredReputationFaction = 0;
    uint32 RequiredReputationRank = 0;
};

struct Item
{
    uint32 entry;
    ItemTemplate definition{};
    auto const* GetTemplate() const { return &definition; }
    uint32 GetEntry() const { return entry; }
};

struct Bag
{
    std::array<std::optional<Item>, 4> items;
    uint32 GetBagSize() const { return items.size(); }
};

struct Player;
struct WorldSession
{
    Player* player = nullptr;
    uint32 account = 1;
    bool headless = true, logout = false, loading = false;

    auto* GetPlayer() const { return player; }
    uint32 GetAccountId() const { return account; }
    bool IsHeadless() const { return headless; }
    bool PlayerLogout() const { return logout; }
    bool PlayerLoading() const { return loading; }
};

struct Guid
{
    uint32 GetCounter() const { return 1; }
};

struct Player
{
    WorldSession* session = nullptr;
    bool inWorld = true, random = true;
    unsigned destroyed = 0, equipped = 0, repairs = 0, generated = 0, lastCap = 0, lastQuality = 0;
    bool factoryFails = false, incremental = true;
    std::array<std::optional<Item>, INVENTORY_SLOT_ITEM_END> main;
    Bag bag;
    ReputationMgr reputation;

    auto* GetSession() const { return session; }
    bool IsInWorld() const { return inWorld; }
    Guid GetGUID() const { return {}; }
    uint8 getClass() const { return 1; }
    int GetTeamId() const { return TEAM_ALLIANCE; }
    uint32 GetLevel() const { return 60; }
    auto& GetReputationMgr() { return reputation; }
    ReputationRank GetReputationRank(uint32) const { return REP_NEUTRAL; }
    Bag* GetBagByPos(uint8 pos) { return pos == INVENTORY_SLOT_BAG_START ? &bag : nullptr; }
    std::optional<Item>& Slot(uint8 pos, uint8 slot)
    {
        return pos == INVENTORY_SLOT_BAG_0 ? main.at(slot) : bag.items.at(slot);
    }
    Item* GetItemByPos(uint8 pos, uint8 slot)
    {
        auto& value = Slot(pos, slot);
        return value ? &*value : nullptr;
    }
    void DestroyItem(uint8 pos, uint8 slot, bool)
    {
        if (Slot(pos, slot))
        {
            ++destroyed;
            Slot(pos, slot).reset();
        }
    }
    InventoryResult CanUseItem(ItemTemplate const*) { return EQUIP_ERR_OK; }
    InventoryResult CanEquipNewItem(uint8 slot, uint16& dest, uint32, bool)
    {
        dest = slot;
        return EQUIP_ERR_OK;
    }
    void EquipNewItem(uint16 slot, uint32 entry, bool)
    {
        main.at(slot) = Item{entry};
        ++equipped;
    }
    void AutoUnequipOffhandIfNeed() {}
    void DurabilityRepairAll(bool, float, bool) { ++repairs; }
};

struct
{
    bool AutoGearCommand = true, AutoGearBisCommand = true, AutoGearCommandAltBots = false;
    int AutoGearQualityLimit = 4, AutoGearScoreLimit = 60;
    bool TwoRoundsGearInit = false;
    unsigned MinEnchantingBotLevel = 65;
    bool IsInRandomAccountList(uint32 account) const { return account == 1; }
} sPlayerbotAIConfig;

struct
{
    bool pvp = false, randomAccount = true, addClassAccount = false;
    unsigned specReads = 0;
    bool IsRandomBot(Player const* bot) const { return bot->random; }
    bool IsRndBotTypeAccount(uint32) const { return randomAccount; }
    bool IsAddClassAccount(uint32) const { return addClassAccount; }
    bool IsSpecPvp(uint32, uint8)
    {
        ++specReads;
        return pvp;
    }
} sRandomPlayerbotMgr;

struct
{
    uint32 account = 1;
    uint32 GetCharacterAccountIdByGuid(Guid) const { return account; }
} fixtureCharacterCache;
inline auto* sCharacterCache = &fixtureCharacterCache;

struct PlayerbotAI
{
    std::string error;
    void TellError(std::string const& text) { error = text; }
    void TellMaster(std::string const&) {}
    static bool IsTank(Player const*) { return false; }
};

struct PlayerbotTextMgr
{
    static PlayerbotTextMgr& instance()
    {
        static PlayerbotTextMgr text;
        return text;
    }
    std::string GetBotTextOrDefault(std::string const& key, std::string const&,
                                    std::map<std::string, std::string> const&) const
    {
        return key;
    }
};

struct ChatHelper
{
    static uint32 parseItemQuality(std::string const& value) { return value == "green" ? 2 : MAX_ITEM_QUALITY; }
    static std::string FormatItemQuality(uint32 quality) { return std::to_string(quality); }
};

struct PlayerbotFactory
{
    PlayerbotFactory(Player*, uint32, uint32, uint32) {}
    void InitAmmo() {}
    void ApplyEnchantAndGemsNew() {}
    static void DestroyEquippedGear(Player* player)
    {
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
            player->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);
    }
    static void AutoGear(Player* player, uint32 quality, uint32 cap, bool incremental, bool = false, bool = true)
    {
        if (player->factoryFails)
            return;
        player->lastCap = cap;
        player->lastQuality = quality;
        player->incremental = incremental;
        player->main[0] = Item{1000};
        ++player->generated;
    }
};

struct
{
    ItemTemplate item;
    auto const* GetItemTemplate(uint32) const { return &item; }
} fixtureObjects;
inline auto* sObjectMgr = &fixtureObjects;
struct
{
    FactionEntry const* LookupEntry(uint32) const { return nullptr; }
} sFactionStore;
struct AiFactory
{
    static uint8 GetPlayerSpecTab(Player const*) { return 0; }
};
struct
{
    bool hasRows = true;
    std::map<uint8, uint32> GetBisForNearest(uint16 limit, uint16, uint8, uint8, uint8, uint16* resolved) const
    {
        *resolved = limit;
        return hasRows ? std::map<uint8, uint32>{{0, 2000}} : std::map<uint8, uint32>{};
    }
} fixtureBis;
inline auto* sBisListMgr = &fixtureBis;

struct Event
{
    std::string param;
    std::string const& getParam() const { return param; }
};
struct BisGearAction
{
    Player* bot;
    PlayerbotAI* botAI;
    bool RunAutogearFallback(uint16 effectiveIlvl);
    bool Execute(Event event);
};
struct AutoGearAction
{
    Player* bot;
    PlayerbotAI* botAI;
    Player* master;
    Player* GetMaster() const { return master; }
    bool Execute(Event event);
};

#include "TrainerAutoGearActions.inc"

struct Setup
{
    Player bot, master;
    WorldSession session;
    PlayerbotAI ai;
    AutoGearAction plain{&bot, &ai, &master};
    BisGearAction bis{&bot, &ai};

    Setup()
    {
        session.player = &bot;
        bot.session = &session;
        bot.main[0] = Item{1};
        bot.main[24] = Item{2};
        bot.bag.items[0] = Item{3};
        master.main[0] = Item{4, {74}};
    }

    bool KeptGear() const
    {
        return bot.main[0] && bot.main[0]->entry == 1 && bot.main[24] && bot.main[24]->entry == 2 && bot.bag.items[0] &&
               bot.bag.items[0]->entry == 3 && !bot.destroyed && !bot.equipped && !bot.generated && !bot.repairs &&
               !bot.reputation.writes;
    }
};

int main()
{
    for (bool altOption : {false, true})
    {
        sPlayerbotAIConfig.AutoGearCommandAltBots = altOption;
        for (uint8 identity = 0; identity < 10; ++identity)
        {
            Setup t;
            if (identity == 0)
            {
                t.session.account = 2;
                t.bot.random = false;
            }
            if (identity == 1)
                t.bot.random = false;
            sRandomPlayerbotMgr.addClassAccount = identity == 2;
            sRandomPlayerbotMgr.randomAccount = identity != 9;
            if (identity == 3)
                t.session.headless = false;
            if (identity == 4)
                t.session.logout = true;
            if (identity == 5)
                t.session.player = &t.master;
            if (identity == 6)
                t.bot.session = nullptr;
            if (identity == 7)
                t.session.loading = true;
            if (identity == 8)
                fixtureCharacterCache.account = 2;
            for (auto const* option : {"", "reset", "match", "green", "reset match", "reset green", "90", "reset 90"})
            {
                CHECK(!t.plain.Execute({option}));
                CHECK(t.KeptGear());
            }
            CHECK(!t.bis.Execute({""}) && t.KeptGear());
            CHECK(!t.bis.Execute({"90"}) && t.KeptGear());
        }

        fixtureCharacterCache.account = 1;
        sRandomPlayerbotMgr.randomAccount = true;
        sRandomPlayerbotMgr.addClassAccount = false;

        for (auto const* option : {"90", "reset 90", "-1", "reset blue 65"})
        {
            Setup t;
            CHECK(!t.plain.Execute({option}) && t.KeptGear());
            CHECK(t.ai.error == "autogear_option_requires_keyword");
        }
        Setup numericBis;
        CHECK(!numericBis.bis.Execute({"90"}) && numericBis.KeptGear());
        CHECK(numericBis.ai.error == "autogear_manual_item_level_unavailable");

        sRandomPlayerbotMgr.pvp = true;
        Setup pvp;
        auto const specReads = sRandomPlayerbotMgr.specReads;
        CHECK(!pvp.bis.Execute({""}) && pvp.KeptGear());
#ifdef COSMIC_PB64_NATIVE_AUTOGEAR
        CHECK(sRandomPlayerbotMgr.specReads == specReads);
#else
        CHECK(sRandomPlayerbotMgr.specReads == specReads + 1);
#endif
        sRandomPlayerbotMgr.pvp = false;

        sPlayerbotAIConfig.AutoGearCommand = sPlayerbotAIConfig.AutoGearBisCommand = false;
        Setup disabled;
        CHECK(!disabled.plain.Execute({"reset"}) && !disabled.bis.Execute({""}) && disabled.KeptGear());
        sPlayerbotAIConfig.AutoGearCommand = sPlayerbotAIConfig.AutoGearBisCommand = true;

#ifdef COSMIC_PB64_NATIVE_AUTOGEAR
        for (auto const* option : {"", "reset", "match", "green", "reset match", "reset green"})
        {
            Setup t;
            t.bot.factoryFails = true;
            CHECK(!t.plain.Execute({option}) && t.KeptGear());
            CHECK(t.ai.error == "autogear_protected_writer_unavailable");
        }
        for (bool rows : {false, true})
        {
            fixtureBis.hasRows = rows;
            Setup bis;
            CHECK(!bis.bis.Execute({""}) && bis.KeptGear());
            CHECK(bis.ai.error == "autogear_protected_writer_unavailable");
        }
#else
        for (auto const* option : {"", "reset", "match", "green", "reset match", "reset green"})
        {
            Setup t;
            CHECK(t.plain.Execute({option}));
            CHECK(t.bot.generated == 1 && t.bot.lastCap == 60);
            auto const value = std::string(option);
            CHECK(t.bot.incremental == !value.starts_with("reset"));
            if (value.ends_with("green"))
                CHECK(t.bot.lastQuality == 2);
        }
        Setup match;
        match.master.main[0]->definition.ItemLevel = 45;
        CHECK(match.plain.Execute({"match"}) && match.bot.lastCap == 45);
        Setup bis;
        CHECK(bis.bis.Execute({""}) && bis.bot.equipped == 1 && bis.bot.destroyed >= 3);
        fixtureBis.hasRows = false;
        Setup fallback;
        CHECK(fallback.bis.Execute({""}) && fallback.bot.generated == 1 && fallback.bot.destroyed == 1);
        fixtureBis.hasRows = true;
#endif
    }
    std::cout << "TrainerAction AutoGear dispatch, target protection and inventory assertions passed\n";
}
