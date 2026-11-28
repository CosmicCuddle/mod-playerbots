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
    DEAD = {"before": True, "after": True, "covering_execution": True}
    CLEAN = case.evidence_findings(STATE, STATE, ["PB59 AutoGear bot=..."])

    def verdict(self, caps=None, dead=None, outcome=(), evidence=None):
        hard, unknown = evidence if evidence is not None else self.CLEAN
        return case.n1a_verdict(self.CAPS if caps is None else caps, self.DEAD if dead is None else dead,
                                list(outcome), hard, unknown)

    def test_manifest_is_not_executed_and_n1b_design_only(self):
        self.assertEqual(case.N1A["status"], "DEFINED / NOT EXECUTED")
        self.assertTrue(case.N1B_STATUS.startswith("DESIGN ONLY"))
        self.assertIs(case.N1A["expect"], case.EXPECT)

    def test_clean_run_with_covering_death_evidence_passes(self):
        self.assertEqual(self.CLEAN, ([], []))
        self.assertEqual(self.verdict(), (case.PASS, []))

    def test_endpoint_samples_alone_are_inconclusive(self):
        for dead in ({"before": True, "after": True}, {"before": True, "after": True, "covering_execution": None},
                     {"before": True, "after": False, "covering_execution": True},
                     {"before": None, "after": True, "covering_execution": True}, {}, None):
            with self.subTest(dead=dead):
                self.assertEqual(case.n1a_verdict(self.CAPS, dead, [], [], [])[0], case.INCONCLUSIVE)

    def test_missing_capability_or_legacy_fallback_is_inconclusive(self):
        for name in case.N1A["capabilities"]:
            with self.subTest(name=name):
                self.assertEqual(self.verdict(caps={**self.CAPS, name: False})[0], case.INCONCLUSIVE)
        _, problems = self.verdict(caps={**self.CAPS, "executor_api": False})
        self.assertTrue(any("legacy fallback, unverified" in p for p in problems))

    def test_unknown_evidence_is_inconclusive_not_unchanged(self):
        for before, after, logs in ((STATE, {"rows": STATE["rows"], "mail": 0}, []), (None, STATE, []),
                                    (STATE, STATE, None)):
            with self.subTest(after=after, logs=logs):
                evidence = case.evidence_findings(before, after, logs)
                self.assertEqual(evidence[0], [])
                self.assertTrue(evidence[1])
                self.assertEqual(self.verdict(evidence=evidence)[0], case.INCONCLUSIVE)

    def test_hard_failure_is_never_masked_by_uncertainty(self):
        changed = case.evidence_findings(STATE, {**STATE, "durability": {100: (59, 60)}}, [])
        wrong = case_outcome_problems([line(refusal=0, ran="true", new=1)], case.EXPECT)
        logged = case.evidence_findings(STATE, STATE, ["Player::DurabilityRepair item 100"])
        for name, kwargs in (("changed", {"evidence": changed}), ("wrong", {"outcome": wrong}),
                             ("logged", {"evidence": logged})):
            for uncertainty in ({}, {"dead": {"before": True, "after": False}},
                                {"caps": {**self.CAPS, "executor_api": False}},
                                {"dead": {}, "caps": {}}):
                with self.subTest(hard=name, uncertainty=uncertainty):
                    verdict, problems = self.verdict(**kwargs, **uncertainty)
                    self.assertEqual(verdict, case.FAIL)
                    if uncertainty:
                        self.assertTrue(any(p.startswith("also uncertain:") for p in problems))

    def test_hard_change_with_partly_unknown_evidence_still_fails(self):
        evidence = case.evidence_findings(STATE, {"rows": [], "mail": 0}, [])  # rows changed, durability unknown
        verdict, problems = self.verdict(evidence=evidence)
        self.assertEqual(verdict, case.FAIL)
        self.assertTrue(any("durability evidence missing" in p for p in problems))

    def test_no_spurious_pass(self):
        import itertools
        caps_options = (self.CAPS, {**self.CAPS, "alive_probe": False})
        dead_options = (self.DEAD, {"before": True, "after": True})
        evidence_options = (self.CLEAN, case.evidence_findings(STATE, None, []),
                            case.evidence_findings(STATE, {**STATE, "mail": 1}, []))
        outcome_options = ((), ("case refusal differs before explicit save",))
        for caps, dead, evidence, outcome in itertools.product(caps_options, dead_options, evidence_options,
                                                               outcome_options):
            verdict, _ = case.n1a_verdict(caps, dead, list(outcome), *evidence)
            clean = caps is self.CAPS and dead is self.DEAD and evidence is self.CLEAN and not outcome
            self.assertEqual(verdict == case.PASS, clean)


if __name__ == "__main__":
    unittest.main()
