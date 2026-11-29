"""Read-only equipped-durability snapshot for the N1a evidence (CS01 #80 7254808945). Not wired into the runner.

The schema was checked against Core88 `d5eee598`:
- `character_inventory(guid, bag, slot, item)`, with `UNIQUE(guid, bag, slot)` and `PRIMARY KEY(item)`;
- `item_instance(guid PK, itemEntry, owner_guid, durability smallint unsigned)`;
- world `item_template(entry, MaxDurability smallint unsigned)`.

Equipped items are `bag = 0` with `slot` 0-18 (EQUIPMENT_SLOT_START..END). The database holds durability as of the
last save only, so a snapshot is evidence only right after an explicit fixture save. That's the runner's existing
pre-save step, which a native run still has to perform.

The parser refuses rather than guesses:
- an orphan row (no item_instance), a foreign owner, a duplicate slot or item, or a NULL or non-numeric field;
- a slot outside 0-18;
- a missing, duplicate or unrequested template row;
- current durability above maximum.

Items with `MaxDurability = 0` are not durable and are left out. A result with no durable item is unknown, not
unchanged, and so is one whose item set differs from the inventory snapshot taken with it.
"""
import re

EQUIPMENT_SLOTS = range(0, 19)
NUM = re.compile(r"(0|[1-9][0-9]{0,9})")


def equipped_query(bot_guid):
    if type(bot_guid) is not int or bot_guid <= 0:
        raise ValueError("bot guid must be a positive int")
    return ("SELECT ci.slot, ci.item, ii.owner_guid, ii.itemEntry, ii.durability FROM character_inventory ci "
            "LEFT JOIN item_instance ii ON ii.guid = ci.item "
            f"WHERE ci.guid = {bot_guid} AND ci.bag = 0 AND ci.slot < 19 ORDER BY ci.slot")


def template_query(entries):
    entries = sorted(set(entries))
    if not entries or not all(type(e) is int and e > 0 for e in entries):
        raise ValueError("template query needs positive int entries")
    return f"SELECT entry, MaxDurability FROM item_template WHERE entry IN ({','.join(map(str, entries))})"


def _ints(row, width):
    if not isinstance(row, (list, tuple)) or len(row) != width:
        return None
    if not all(isinstance(v, str) and NUM.fullmatch(v) for v in row):
        return None
    return tuple(int(v) for v in row)


def parse_equipped(bot_guid, rows):
    """[(slot, item, entry, current)] or (None, problems)."""
    problems, out, slots, items = [], [], set(), set()
    for raw in rows:
        row = _ints(raw, 5)
        if row is None:
            problems.append("equipped row malformed, NULL or orphaned")
            continue
        slot, item, owner, entry, current = row
        if slot not in EQUIPMENT_SLOTS:
            problems.append("equipped slot out of range")
        if owner != bot_guid:
            problems.append("equipped item owned by another character")
        if slot in slots or item in items:
            problems.append("duplicate equipped slot or item")
        if item == 0 or entry == 0:
            problems.append("equipped item without guid or entry")
        slots.add(slot)
        items.add(item)
        out.append((slot, item, entry, current))
    return (None, problems) if problems else (out, [])


def parse_templates(entries, rows):
    problems, maxima = [], {}
    for raw in rows:
        row = _ints(raw, 2)
        if row is None:
            problems.append("template row malformed")
            continue
        entry, maximum = row
        if entry in maxima:
            problems.append("duplicate template row")
        elif entry not in entries:
            problems.append("unrequested template row")
        maxima[entry] = maximum
    if set(entries) - set(maxima):
        problems.append("equipped entry has no template row")
    return (None, problems) if problems else (maxima, [])


def durability_snapshot(bot_guid, equipped_rows, template_rows, inventory_rows=None):
    """({item: (current, max)}, problems). Problems mean the evidence is unknown; never treat it as unchanged."""
    equipped, problems = parse_equipped(bot_guid, equipped_rows)
    if problems:
        return None, problems
    maxima, problems = parse_templates({e for _, _, e, _ in equipped}, template_rows)
    if problems:
        return None, problems
    durable = {}
    for _, item, entry, current in equipped:
        maximum = maxima[entry]
        if maximum == 0:
            continue
        if current > maximum:
            return None, ["current durability above maximum"]
        durable[item] = (current, maximum)
    if not durable:
        return None, ["no durable equipped item: durability unobservable"]
    if inventory_rows is not None:
        inventory_equipped = {item for bag, slot, item, _ in inventory_rows if bag == 0 and slot in EQUIPMENT_SLOTS}
        if inventory_equipped != {item for _, item, _, _ in equipped}:
            return None, ["equipped set differs from the inventory snapshot taken with it"]
    return durable, []
