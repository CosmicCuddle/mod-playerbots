# AutoGear acceptance: execution handoff for a native tester

CS01 [#80 7256731037](https://github.com/CosmicCuddle/Naxxramas-Server-Coordination/issues/80#issuecomment-7256731037).
**This document grants no approval for a native run.** Use it only after the owner or CS01 explicitly approves a run
within the already approved fixture scope: the baseline, stranger and BiS phases. The exact tuple and fixture inputs
are in `tests/PB83_NATIVE_ACCEPTANCE_PREREQUISITES.md`; the detailed case rules are in
`tests/acceptance/autogear/AUTOGEAR_ACCEPTANCE.md`.

## Scope

| Run | In scope | Command switch | Cases |
|---|---|---|---|
| Baseline (BiS disabled) | yes | none | 9 |
| Stranger senders | yes | `--stranger-cases` (baseline phase only) | baseline 9 + 4 |
| Enabled BiS | yes, **on a separate new install and database** | `--bis-phase` | 2 |
| N1a dead-bot NotReady | **no**: defined only; would be INCONCLUSIVE at best | not wired | — |
| N1b real quarantine | **no**: design only | — | — |

## Each run, in order

1. **Fresh inputs:**
   - a new disposable install built from the exact tuple, with its build tree;
   - an operator build manifest;
   - a new dedicated database instance and its identity record (no global grants);
   - a protected 600 password file holding a disposable password;
   - the DBC directory;
   - a new `--prefix` such as `agacc1`, with `agacc2` for the BiS run.

   Never reuse an install or database between runs.
2. **Preflight only.** It writes nothing:
   ```bash
   python3 tests/acceptance/autogear/run_autogear_acceptance.py --preflight-only --isolated-fixture \
     --dist <install> --build-dir <build tree> --dbc <dbc dir> --source-dir <core source> \
     --mysql "127.0.0.1;<port>;<user>" --mysql-password-file <600 file> --prefix agacc1 \
     --expected-cap <independently reviewed cap> --build-manifest <manifest.json> \
     --expect-db-identity <identity.json> \
     --expect-tuple core=d5eee59878bed7991611b0bf6764e73e03885b39 \
     --expect-tuple mod-playerbots=<PB head from PB83_NATIVE_ACCEPTANCE_PREREQUISITES.md> \
     --expect-tuple mod-individual-progression=c1725f84abd382d0d314eccfa6bbed0b4aa89b23 \
     --expect-tuple mod-character-services=f43bc2c98aa7a291b673158fd578be304607b5e1 \
     --expect-tuple mod-naxxramas-core=80e9de1c39a6dc995188a80c31a5e785d0f2a6f9
   ```
   **Stop** unless it exits 0. Keep its JSON output.

   **Tuple provenance.** The tuple above is the historical **Core88 baseline**. It is kept as the record of what
   this handoff was written against, and it is **not** silently repinned. A run against a newer Core (for example
   Core139 or Core146) needs an explicit **proposed candidate tuple** with all five components, each one approved
   by the owner and CS01 and recorded beside this baseline. Until that exists, there is no approved pin for the
   candidate, and the run does not happen: fail closed. Never mix baseline and candidate components.

   The preflight enforces the following:
   - **Exactly five components.** No subset, duplicate or extra name is allowed, and the grammar uses a full match.
   - **Clean checkouts.** Each checkout must be exactly at its pin and clean. Untracked, non-ignored files count
     as dirty, both in Core outside the listed module roots and inside each module.
   - **No unlisted modules.** Any directory under `modules/` that is not in the tuple is refused.
3. **Run.** Repeat the same arguments without `--preflight-only`, adding:
   - `--world-sql <core>/modules/mod-naxxramas-core/docs/install/2026_10_13_00_ep_tower_lock_module_bind.sql`;
   - `--report agacc1_report.json`;
   - `--stranger-cases` or `--bis-phase` as required.

   For the BiS run, use the new install, database and prefix, and a separately derived BiS cap.
4. **Stop conditions.** The runner refuses in each of these cases. **Do not** retry by weakening an input:
   - a startup-gate refusal: a foreign or unknown listener, PID reuse, an early exit, or a timeout;
   - a preflight refusal;
   - any refusal before the first write.

## Pass criteria and what to report

- **A run passes only** when the report shows `total == expected == passed`. `release_acceptance` is always
  `false`, because native command correlation and durable receipts are still unresolved.
- **Report back:**
  - the exact tuple;
  - the preflight JSON;
  - the run report (`<install>/logs/<prefix>/<report>.json`), which is secret-scrubbed;
  - the runner's exit code;
  - any refusal text, which carries no database stderr.

  **Never** attach the password file, the identity file's grant values beyond the allowlist, or any server log
  that hasn't been reviewed.
- **Not shown by a passing run:**
  - native command nonces or receipts;
  - durable save or readback;
  - N1a or N1b;
  - silent party or channel drops, cross-faction or guild strangers;
  - release acceptance.

## Teardown

The runner stops only the server processes it started. Keep the install and database for the evidence, or delete
them; neither is ever reused. No owner config, database or install is touched at any point.
