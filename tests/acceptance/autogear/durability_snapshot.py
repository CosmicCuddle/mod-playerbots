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
UINT32, UINT16, UINT8 = 2**32 - 1, 2**16 - 1, 2**8 - 1
# Column bounds from the Core88 schema: guid/item/owner/entry int unsigned; slot tinyint unsigned;
# durability and MaxDurability smallint unsigned.
EQUIPPED_BOUNDS = (UINT8, UINT32, UINT32, UINT32, UINT16)   # slot, item, owner, entry, durability
TEMPLATE_BOUNDS = (UINT32, UINT16)                          # entry, MaxDurability
INVENTORY_BOUNDS = (UINT32, UINT8, UINT32, UINT32)          # bag, slot, item, entry


def _is_uint(value, bound):
    return type(value) is int and 0 <= value <= bound


def equipped_query(bot_guid):
    if not _is_uint(bot_guid, UINT32) or bot_guid == 0:
        raise ValueError("bot guid must be a positive uint32")
    return ("SELECT ci.slot, ci.item, ii.owner_guid, ii.itemEntry, ii.durability FROM character_inventory ci "
            "LEFT JOIN item_instance ii ON ii.guid = ci.item "
            f"WHERE ci.guid = {bot_guid} AND ci.bag = 0 AND ci.slot < 19 ORDER BY ci.slot")


def template_query(entries):
    entries = list(entries)
    # Validate every value before deduplicating, so True and 1 can't alias.
    if not entries or not all(_is_uint(e, UINT32) and e > 0 for e in entries):
        raise ValueError("template query needs positive uint32 entries")
    return f"SELECT entry, MaxDurability FROM item_template WHERE entry IN ({','.join(map(str, sorted(set(entries))))})"


def _ints(row, bounds):
    if not isinstance(row, (list, tuple)) or len(row) != len(bounds):
        return None
    if not all(isinstance(v, str) and NUM.fullmatch(v) for v in row):
        return None
    values = tuple(int(v) for v in row)
    return values if all(v <= b for v, b in zip(values, bounds)) else None


def parse_inventory(rows):
    """The runner's inventory snapshot, mandatory: [(bag, slot, item, entry)] of in-range ints, no duplicate
    (bag, slot) or item. Returns the equipped {(slot, item, entry)} set, or (None, problems)."""
    if not isinstance(rows, list) or not rows:
        return None, ["inventory snapshot missing or empty"]
    places, items, equipped = set(), set(), set()
    for row in rows:
        if not (isinstance(row, tuple) and len(row) == 4 and
                all(_is_uint(v, b) for v, b in zip(row, INVENTORY_BOUNDS))):
            return None, ["inventory row malformed or out of range"]
        bag, slot, item, entry = row
        if (bag, slot) in places or item in items or item == 0:
            return None, ["inventory snapshot has a duplicate place or item"]
        places.add((bag, slot))
        items.add(item)
        if bag == 0 and slot in EQUIPMENT_SLOTS:
            equipped.add((slot, item, entry))
    return equipped, []
def parse_equipped(bot_guid, rows):
    """[(slot, item, entry, current)] or (None, problems)."""
    problems, out, slots, items = [], [], set(), set()
    for raw in rows:
        row = _ints(raw, EQUIPPED_BOUNDS)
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
        row = _ints(raw, TEMPLATE_BOUNDS)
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


def durability_snapshot(bot_guid, equipped_rows, template_rows, inventory_rows):
    """({item: (current, max)}, problems). Problems mean the evidence is unknown; never treat it as unchanged.

    `inventory_rows` is mandatory: the equipped (slot, item, entry) tuples must equal the inventory snapshot's
    exactly, so a changed slot or entry, a missing or extra item, or a duplicate is refused.
    """
    inventory_equipped, problems = parse_inventory(inventory_rows)
    if problems:
        return None, problems
    equipped, problems = parse_equipped(bot_guid, equipped_rows)
    if problems:
        return None, problems
    if {(slot, item, entry) for slot, item, entry, _ in equipped} != inventory_equipped:
        return None, ["equipped set differs from the inventory snapshot taken with it"]
    maxima, problems = parse_templates({e for _, _, e, _ in equipped}, template_rows)
    if problems:
        return None, problems
    durable = {}
    for _, item, entry, current in equipped:
        maximum = maxima[entry]
        if current > maximum:
            return None, ["current durability above maximum (or nonzero on a non-durable item)"]
        if maximum:
            durable[item] = (current, maximum)
    if not durable:
        return None, ["no durable equipped item: durability unobservable"]
    return durable, []
