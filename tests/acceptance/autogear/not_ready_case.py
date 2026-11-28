"""Synthetic definition of the NotReady (A1) native case. DEFINED, NOT EXECUTED.

It is not in `Runner.cases()` and changes no case count. It states what a later native run must
show, and what it needs before it may run at all.

Capabilities, all required:
- `executor_api`: the build has `PB59_AUTOGEAR_CORE_BATCH`. Without the executor API,
  `PlayerAutoGearInventory::Ready()` returns true, so NotReady can never occur. That fallback is
  legacy and unverified, not native readiness proof, and the case refuses to run on it.
- `quarantine_fixture`: a reviewed, fixture-only way to put one random bot into Core's inventory
  quarantine (`CapturePB59InventoryStamp()` returns nothing). None exists in the R1 tuple.
- `readiness_probe`: a read-only way to confirm the quarantine both before and after the command.

Invariants on a pass:
- exactly one result line, `refusal=10 ran=false stripped=0 new=0 revoked=0`;
- inventory rows, mail count and equipped durability are unchanged;
- no finisher, repair or factory log line;
- the quarantine is still set afterwards: never reset, bypassed or retried.
"""

CASE_ID = "N1 quarantined random bot: AutoGear refused as NotReady"
STATUS = "DEFINED / NOT EXECUTED"
COMMAND = "autogear"
EXPECT = {"refusal": 10, "ran": 0, "unchanged": True}
CAPABILITIES = ("executor_api", "quarantine_fixture", "readiness_probe")
FORBIDDEN_LOG_MARKERS = ("DurabilityRepair", "AutoGear finisher", "PlayerbotFactory")


def blockers(capabilities):
    """Why the case may not run; empty only when every capability is present and proven."""
    problems = []
    for name in CAPABILITIES:
        if capabilities.get(name) is not True:
            problems.append(f"{name} unavailable")
    if capabilities.get("executor_api") is not True:
        problems.append("without the executor API, Ready() is always true: legacy fallback, unverified")
    return problems


def invariant_problems(before, after, quarantined_before, quarantined_after, log_lines):
    """Evidence beyond the result line. `before`/`after` hold inventory rows, mail and durability."""
    problems = []
    if not quarantined_before:
        problems.append("bot was not quarantined before the command; the case proves nothing")
    if not quarantined_after:
        problems.append("quarantine was cleared: reset, bypass or retry")
    for key in ("rows", "mail", "durability"):
        if key not in before or key not in after:
            problems.append(f"{key} evidence missing")
        elif before[key] != after[key]:
            problems.append(f"{key} changed on a NotReady refusal")
    for line in log_lines:
        if any(marker in line for marker in FORBIDDEN_LOG_MARKERS):
            problems.append(f"gear activity logged on a NotReady refusal: {line[:80]}")
    return problems


# --- N1a: NotReady from a dead bot (design PB79 section 2). DEFINED / NOT EXECUTED. ----------------------------
# No new mechanism is needed: Core's stamp is withheld while !IsAlive() (PlayerStorage.cpp:471). The operator GM
# account kills the bot with the stock `.die` command, then the commander sends `autogear`. Death does not stop
# the AI tick (that applies only to quarantine), so the queued world operation reaches the gate.
N1A = {
    "id": "N1a dead random bot: AutoGear refused as NotReady",
    "status": "DEFINED / NOT EXECUTED",
    "readiness_source": "Player::IsAlive() == false (part of CapturePB59InventoryStamp)",
    "capabilities": ("executor_api", "gm_die_command", "alive_probe"),
    "steps": (
        "preflight (PR77) and startup gate (PR78-PR80)",
        "probe: bot alive; record inventory, mail, durability",
        "operator: .die on the bot",
        "probe: bot dead",
        "commander: autogear",
        "wait for exactly one result line",
        "probe: bot still dead",
        "record inventory, mail, durability again",
    ),
    "expect": EXPECT,
    "proves": "the readiness gate refuses on a real Core not-ready state",
    "does_not_prove": "the quarantine-specific A1 path (N1b)",
}
# N1b (real quarantine) is DESIGN ONLY until its scope is approved: tests/PB79_QUARANTINE_FIXTURE_DESIGN.md.
N1B_STATUS = "DESIGN ONLY: needs approved Core and Playerbots fixture seams"

PASS, FAIL, INCONCLUSIVE = "PASS", "FAIL", "INCONCLUSIVE"


def n1a_blockers(capabilities):
    problems = [f"{name} unavailable" for name in N1A["capabilities"] if capabilities.get(name) is not True]
    if capabilities.get("executor_api") is not True:
        problems.append("without the executor API, Ready() is always true: legacy fallback, unverified")
    return problems


def evidence_findings(before, after, log_lines):
    """(hard, unknown): a change or forbidden log line is a hard observed failure; missing evidence is unknown."""
    hard, unknown = [], []
    for key in ("rows", "mail", "durability"):
        if before is None or after is None or key not in before or key not in after:
            unknown.append(f"{key} evidence missing")
        elif before[key] != after[key]:
            hard.append(f"{key} changed on a NotReady refusal")
    if log_lines is None:
        unknown.append("log evidence missing")
    else:
        for line in log_lines:
            if any(marker in line for marker in FORBIDDEN_LOG_MARKERS):
                hard.append(f"gear activity logged on a NotReady refusal: {line[:80]}")
    return hard, unknown


def n1a_verdict(capabilities, dead_evidence, outcome_problems, hard_findings, unknown_findings):
    """Hard observed failures first, then uncertainty, then PASS.

    - FAIL whenever the result line is wrong or inventory, mail, durability or the log show activity, even if the
      bot may have revived or a capability is missing: a hard change is never masked as INCONCLUSIVE. The
      uncertainty is listed alongside, for review.
    - INCONCLUSIVE when a capability is missing, any evidence is unknown, or death is not proven across the command.
      Two endpoint samples (`before`, `after`) are not enough: `covering_execution` must be reviewed evidence that
      the bot was dead when the world operation ran.
    - PASS only with none of the above.
    """
    uncertain = list(n1a_blockers(capabilities)) + list(unknown_findings)
    dead = dead_evidence or {}
    if not all(dead.get(key) is True for key in ("before", "after", "covering_execution")):
        uncertain.append("bot not proven dead across the command execution (revived, unknown or endpoints only)")
    hard = list(outcome_problems) + list(hard_findings)
    if hard:
        return FAIL, hard + [f"also uncertain: {u}" for u in uncertain]
    if uncertain:
        return INCONCLUSIVE, uncertain
    return PASS, []
