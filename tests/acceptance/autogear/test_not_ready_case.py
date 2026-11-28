"""The NotReady case definition: refuses to run without capabilities, and passes only real NotReady."""
import unittest
from pathlib import Path

import not_ready_case as case
from case_outcome import case_outcome_problems
from test_not_ready_oracle import line

STATE = {"rows": [(0, 0, 100, 20)], "mail": 0, "durability": {100: (60, 60)}}
ALL = {name: True for name in case.CAPABILITIES}


class NotReadyCaseTest(unittest.TestCase):
    def test_marked_not_executed_and_not_wired(self):
        self.assertEqual(case.STATUS, "DEFINED / NOT EXECUTED")
        runner = Path(__file__).with_name("run_autogear_acceptance.py").read_text()
        self.assertNotIn("not_ready_case", runner)
        self.assertIn("EXPECTED_CASES = 9", runner)

    def test_every_capability_is_required(self):
        self.assertEqual(case.blockers(ALL), [])
        for name in case.CAPABILITIES:
            for value in (False, None, "yes"):
                with self.subTest(name=name, value=value):
                    self.assertTrue(case.blockers({**ALL, name: value}))

    def test_legacy_fallback_is_listed_unverified(self):
        problems = case.blockers({**ALL, "executor_api": False})
        self.assertTrue(any("legacy fallback, unverified" in p for p in problems))

    def test_expectation_matches_only_not_ready(self):
        self.assertEqual(case_outcome_problems([line()], case.EXPECT), [])
        for other in (line(refusal=0, ran="true", new=1), line(refusal=2), line(refusal=9), line(ran="true")):
            with self.subTest(line=other):
                self.assertTrue(case_outcome_problems([other], case.EXPECT))
        self.assertTrue(case_outcome_problems([line(), line()], case.EXPECT))
        self.assertTrue(case_outcome_problems([], case.EXPECT))

    def test_invariants(self):
        self.assertEqual(case.invariant_problems(STATE, STATE, True, True, ["PB59 AutoGear bot=..."]), [])
        changed = {**STATE, "durability": {100: (59, 60)}}
        cases = [
            (STATE, changed, True, True, []),
            (STATE, {**STATE, "mail": 1}, True, True, []),
            (STATE, {**STATE, "rows": []}, True, True, []),
            (STATE, {"rows": STATE["rows"], "mail": 0}, True, True, []),
            (STATE, STATE, False, True, []),
            (STATE, STATE, True, False, []),
            (STATE, STATE, True, True, ["Player::DurabilityRepair item 100"]),
        ]
        for args in cases:
            with self.subTest(args=args):
                self.assertTrue(case.invariant_problems(*args))


class N1aManifestTest(unittest.TestCase):
    CAPS = {name: True for name in case.N1A["capabilities"]}

    def test_manifest_is_not_executed_and_n1b_design_only(self):
        self.assertEqual(case.N1A["status"], "DEFINED / NOT EXECUTED")
        self.assertTrue(case.N1B_STATUS.startswith("DESIGN ONLY"))
        self.assertIs(case.N1A["expect"], case.EXPECT)

    def test_clean_dead_bot_run_passes(self):
        self.assertEqual(case.n1a_verdict(self.CAPS, True, True, [], []), (case.PASS, []))

    def test_revive_or_unknown_is_inconclusive_never_pass(self):
        for before, after in ((True, False), (False, True), (None, True), (True, None), (False, False)):
            with self.subTest(before=before, after=after):
                self.assertEqual(case.n1a_verdict(self.CAPS, before, after, [], [])[0], case.INCONCLUSIVE)

    def test_missing_capability_is_inconclusive(self):
        for name in case.N1A["capabilities"]:
            with self.subTest(name=name):
                verdict, problems = case.n1a_verdict({**self.CAPS, name: False}, True, True, [], [])
                self.assertEqual(verdict, case.INCONCLUSIVE)
        _, problems = case.n1a_verdict({**self.CAPS, "executor_api": False}, True, True, [], [])
        self.assertTrue(any("legacy fallback, unverified" in p for p in problems))

    def test_wrong_outcome_or_changed_evidence_fails(self):
        wrong = case_outcome_problems([line(refusal=0, ran="true", new=1)], case.EXPECT)
        self.assertEqual(case.n1a_verdict(self.CAPS, True, True, wrong, [])[0], case.FAIL)
        changed = case.invariant_problems(STATE, {**STATE, "mail": 1}, True, True, [])
        self.assertEqual(case.n1a_verdict(self.CAPS, True, True, [], changed)[0], case.FAIL)


if __name__ == "__main__":
    unittest.main()
