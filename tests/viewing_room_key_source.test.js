const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const root = path.resolve(__dirname, "..", "src/Ai/Base/Actions");
const read = name => fs.readFileSync(path.join(root, name), "utf8");
const header = read("LootAction.h");
const loot = read("LootAction.cpp");
const roll = read("LootRollAction.cpp");

test("only Viewing Room Key is reserved by exact item ID", () => {
    assert.match(header, /static constexpr bool IsPlayerReservedLoot\(uint32 itemid\) \{ return itemid == 13873; \}/);
});

test("explicit reservation takes priority over always-loot and quest rules", () => {
    const body = loot.split("bool StoreLootAction::IsLootAllowed(uint32 itemid, PlayerbotAI* botAI)")[1];
    assert.match(body, /^\s*\{\s*if \(IsPlayerReservedLoot\(itemid\)\)\s*return false;/);
});

test("automatic storage rejects the reserved item before all loot types and preserves release", () => {
    const body = loot.split("bool StoreLootAction::Execute(Event event)")[1].split("bool StoreLootAction::IsLootAllowed")[0];
    assert.match(body, /if \(IsPlayerReservedLoot\(itemid\)\)\s*continue;\s*if \(loot_type != LOOT_SKINNING && !IsLootAllowed\(itemid, botAI\)\)/);
    assert.ok(body.indexOf("if (IsPlayerReservedLoot(itemid))") < body.indexOf("CMSG_AUTOSTORE_LOOT_ITEM"));
    assert.ok(body.indexOf("CMSG_LOOT_RELEASE") > body.indexOf("CMSG_AUTOSTORE_LOOT_ITEM"));
});

test("group roll passes before item usage and continues handling other rolls", () => {
    const body = roll.split("bool LootRollAction::Execute")[1].split("RollVote LootRollAction::CalculateRollVote")[0];
    assert.match(body, /uint32 itemId = roll->itemid;\s*if \(StoreLootAction::IsPlayerReservedLoot\(itemId\)\)\s*\{\s*group->CountRollVote\(bot->GetGUID\(\), guid, PASS\);\s*voted = true;\s*continue;\s*\}/);
    assert.ok(body.indexOf("IsPlayerReservedLoot") < body.indexOf("AI_VALUE2(ItemUsage"));
});

test("master-triggered roll uses same pass guard before item usage", () => {
    const body = roll.split("RollVote LootRollAction::CalculateRollVote(ItemTemplate const* proto, ItemUsage usage)")[1];
    assert.match(body, /^\s*\{\s*if \(StoreLootAction::IsPlayerReservedLoot\(proto->ItemId\)\)\s*return PASS;/);
    assert.match(body, /group->CountRollVote\(bot->GetGUID\(\), creatureGuid, CalculateRollVote\(proto\)\)/);
});
