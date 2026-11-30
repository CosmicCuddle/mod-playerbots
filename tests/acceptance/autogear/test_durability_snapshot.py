"""Durability snapshot parser on fictional `mysql -N -B` rows. No database is used."""
import unittest

import not_ready_case as case
from durability_snapshot import durability_snapshot, equipped_query, template_query

BOT = 42
EQUIPPED = [["0", "100", "42", "1001", "55"], ["4", "101", "42", "1002", "70"], ["17", "102", "42", "1003", "0"]]
TEMPLATES = [["1001", "60"], ["1002", "80"], ["1003", "0"]]  # 1003 (e.g. a relic) is not durable
INVENTORY = [(0, 0, 100, 1001), (0, 4, 101, 1002), (0, 17, 102, 1003), (0, 23, 200, 5)]


class DurabilitySnapshotTest(unittest.TestCase):
    def test_well_formed_snapshot(self):
        snap, problems = durability_snapshot(BOT, EQUIPPED, TEMPLATES, INVENTORY)
        self.assertEqual(problems, [])
        self.assertEqual(snap, {100: (55, 60), 101: (70, 80)})
        self.assertEqual(case.snapshot_problem("durability", snap), None)

    def test_queries_are_bounded(self):
        q = equipped_query(BOT)
        self.assertIn("ci.guid = 42 AND ci.bag = 0 AND ci.slot < 19", q)
        self.assertIn("LEFT JOIN item_instance", q)
        self.assertEqual(template_query([1002, 1001, 1001]),
                         "SELECT entry, MaxDurability FROM item_template WHERE entry IN (1001,1002)")
        for bad in (0, -1, "42", 4.2, True, 2**32):
            with self.subTest(guid=bad), self.assertRaises(ValueError):
                equipped_query(bad)
        for bad in ([], ["1"], [0], [True], [1, True], [True, 1], [2**32], [-1]):
            with self.subTest(entries=bad), self.assertRaises(ValueError):
                template_query(bad)

    def refused(self, equipped=EQUIPPED, templates=TEMPLATES, inventory=INVENTORY):
        snap, problems = durability_snapshot(BOT, equipped, templates, inventory)
        self.assertIsNone(snap)
        self.assertTrue(problems)
        return problems

    def test_orphan_null_or_malformed_rows_refuse(self):
        for row in (["0", "100", "NULL", "NULL", "NULL"], ["0", "100", "42", "1001"], ["0", "100", "42", "1001", "-1"],
                    ["0", "100", "42", "1001", "5.5"], ["0", "100", "42", "1001", " 5"], ["00", "100", "42", "1001", "5"],
                    ("0", "100", "42", "1001", 5), "0\t100"):
            with self.subTest(row=row):
                self.refused(equipped=[row] + EQUIPPED[1:])

    def test_foreign_owner_duplicate_or_out_of_range_refuse(self):
        self.refused(equipped=[["0", "100", "43", "1001", "55"]] + EQUIPPED[1:])
        self.refused(equipped=EQUIPPED + [["0", "103", "42", "1001", "1"]])
        self.refused(equipped=EQUIPPED + [["5", "100", "42", "1001", "1"]])
        self.refused(equipped=[["19", "100", "42", "1001", "55"]] + EQUIPPED[1:])
        self.refused(equipped=[["0", "0", "42", "1001", "55"]] + EQUIPPED[1:])
        self.refused(equipped=[["0", "100", "42", "0", "55"]] + EQUIPPED[1:],
                     inventory=[(0, 0, 100, 0)] + INVENTORY[1:])

    def test_template_problems_refuse(self):
        self.refused(templates=TEMPLATES[:1] + TEMPLATES[2:])           # missing
        self.refused(templates=TEMPLATES + [["1001", "60"]])             # duplicate
        self.refused(templates=TEMPLATES + [["9999", "10"]])             # unrequested
        self.refused(templates=[["1001", "NULL"]] + TEMPLATES[1:])       # malformed

    def test_current_above_maximum_refuses(self):
        self.refused(templates=[["1001", "50"]] + TEMPLATES[1:])

    def test_empty_or_non_durable_set_is_unknown(self):
        self.assertIn("unobservable", self.refused(equipped=[], templates=[], inventory=[(0, 23, 200, 5)])[0])
        self.assertIn("missing or empty", self.refused(equipped=[], templates=[], inventory=[])[0])
        self.assertIn("unobservable", self.refused(equipped=EQUIPPED[2:], templates=TEMPLATES[2:],
                                                   inventory=INVENTORY[2:])[0])

    def test_partial_result_against_inventory_is_unknown(self):
        self.assertIn("differs", self.refused(equipped=EQUIPPED[:2], templates=TEMPLATES[:2])[0])
        extra = INVENTORY + [(0, 5, 300, 1004)]
        self.assertIn("differs", self.refused(inventory=extra)[0])

    def test_unknown_snapshot_feeds_n1a_as_unknown(self):
        state = {"rows": INVENTORY, "mail": 0, "durability": None}
        hard, unknown = case.evidence_findings(state, dict(state), {"since": 0, "until": 1, "lines": []})
        self.assertEqual(hard, [])
        self.assertTrue(unknown)



class DurabilityBoundsTest(unittest.TestCase):
    """CS01 7256731037: mandatory inventory, exact equipped tuples, numeric bounds, non-durable consistency."""

    def run_snapshot(self, equipped=EQUIPPED, templates=TEMPLATES, inventory=INVENTORY):
        return durability_snapshot(BOT, equipped, templates, inventory)

    def test_inventory_is_mandatory_and_well_formed(self):
        for inventory in (None, [], "rows", [(0, 0, 100)], [[0, 0, 100, 1001]], [(0, 0, 100, "1001")],
                          [(0, 0, 100, True)], [(0, 256, 100, 1001)], [(0, 0, 2**32, 1001)], [(0, 0, -1, 1001)]):
            with self.subTest(inventory=inventory):
                snap, problems = self.run_snapshot(inventory=inventory)
                self.assertIsNone(snap)
                self.assertTrue(problems[0].startswith("inventory"), problems)

    def test_duplicate_inventory_rows_refuse(self):
        for inventory in (INVENTORY + [INVENTORY[0]], INVENTORY + [(0, 0, 999, 1001)], INVENTORY + [(1, 3, 100, 1)]):
            with self.subTest(inventory=inventory[-1]):
                self.assertIsNone(self.run_snapshot(inventory=inventory)[0])

    def test_changed_slot_or_entry_with_same_items_refuses(self):
        moved = [(0, 1, 100, 1001)] + INVENTORY[1:]     # same item guid, different slot
        retyped = [(0, 0, 100, 1999)] + INVENTORY[1:]   # same item guid, different entry
        for inventory in (moved, retyped):
            with self.subTest(inventory=inventory[0]):
                snap, problems = self.run_snapshot(inventory=inventory)
                self.assertIsNone(snap)
                self.assertIn("differs", problems[0])

    def test_numeric_bounds_per_column(self):
        for row in (["255", "100", "42", "1001", "55"],          # slot fits tinyint but not an equipment slot
                    ["256", "100", "42", "1001", "55"],          # slot beyond tinyint
                    ["0", "4294967296", "42", "1001", "55"],     # item beyond uint32
                    ["0", "100", "4294967296", "1001", "55"],    # owner beyond uint32
                    ["0", "100", "42", "4294967296", "55"],      # entry beyond uint32
                    ["0", "100", "42", "1001", "65536"]):        # durability beyond uint16
            with self.subTest(row=row):
                self.assertIsNone(self.run_snapshot(equipped=[row] + EQUIPPED[1:])[0])
        self.assertIsNone(self.run_snapshot(templates=[["1001", "65536"]] + TEMPLATES[1:])[0])

    def test_nonzero_current_on_non_durable_item_refuses(self):
        equipped = EQUIPPED[:2] + [["17", "102", "42", "1003", "5"]]
        snap, problems = self.run_snapshot(equipped=equipped)
        self.assertIsNone(snap)
        self.assertIn("non-durable", problems[0])

    def test_controls_zero_durability_and_non_durable_items_are_legitimate(self):
        broken = [["0", "100", "42", "1001", "0"]] + EQUIPPED[1:]   # a broken but durable item
        snap, problems = self.run_snapshot(equipped=broken)
        self.assertEqual(problems, [])
        self.assertEqual(snap, {100: (0, 60), 101: (70, 80)})
        self.assertNotIn(102, self.run_snapshot()[0])               # non-durable relic, zero current: excluded
        self.assertEqual(case.snapshot_problem("durability", snap), None)


if __name__ == "__main__":
    unittest.main()


class Cs02DurabilityFixturesTest(unittest.TestCase):
    """CS02 #52 7275794697 P13/P22."""

    def test_p13_zero_item_outside_equipment_slots_refused(self):
        snap, problems = durability_snapshot(BOT, EQUIPPED, TEMPLATES, INVENTORY + [(0, 24, 0, 5)])
        self.assertIsNone(snap)
        self.assertTrue(problems[0].startswith("inventory"))

    def test_p22_equipped_bag_slots_19_to_22_are_not_equipment(self):
        bags = [(0, 19, 300, 4500), (0, 20, 301, 4500), (0, 21, 302, 4500), (0, 22, 303, 4500)]
        snap, problems = durability_snapshot(BOT, EQUIPPED, TEMPLATES, INVENTORY + bags)
        self.assertEqual(problems, [])
        self.assertEqual(snap, {100: (55, 60), 101: (70, 80)})
