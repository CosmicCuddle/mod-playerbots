# AutoGear native acceptance: prerequisites and immutable tuple manifest

CS01 [#80 7246923347](https://github.com/CosmicCuddle/Naxxramas-Server-Coordination/issues/80#issuecomment-7246923347).
**This is a list of what a native run would need. It does not ask for, or assume, owner approval of any native
run.** Nothing here has been built, started or run against a database.

## 1. Immutable source tuple

| Component | Exact SHA | Notes |
|---|---|---|
| Core | `d5eee59878bed7991611b0bf6764e73e03885b39` (Core88) | Executor API v1 (`COSMIC_PB59_INVENTORY_BATCH_API_VERSION == 1`). No Core120, Core129 or Core130 dependency |
| Playerbots | the head of this branch (the PR83 draft) | Test-only chain on PB68 `f68ed339`. The only runtime change is PR74, see below |
| Individual Progression | `c1725f84abd382d0d314eccfa6bbed0b4aa89b23` | |
| Character Services | `f43bc2c9` (short SHA; **the full SHA has to be confirmed by the operator** before `--expect-tuple`) | |
| Naxxramas Core | `80e9de1c39a6dc995188a80c31a5e785d0f2a6f9` | Provides the EP tower bind SQL used by `--world-sql` |

Use `--expect-tuple` and `--build-manifest` with the full 40-character SHAs. Preflight refuses anything else.

**Playerbots chain** (each item is a draft child of the one before):

| PR | Head | Kind |
|---|---|---|
| PB68 base | `f68ed339` | runtime baseline |
| PR69–PR74, composed | `2eaaac7d` | tests and docs; **PR74 is `src/`**: the readiness gate (`Refusal::NotReady`), two files, default OFF |
| PR75 | `5e131910` | oracle accepts NotReady=10; stale alt-bot assertion fixed |
| PR77 | `fcabcd63` | preflight: build manifest, database identity, listener-ownership library |
| PR78 | `7bac9925` | composes PR76 (retirement stubs); secret-safe MySQL calls; ownership startup gate; NotReady case definition |
| PR79 | `4ba8f116` | startup-gate deadline and credential-file races; quarantine design (N1b) |
| PR80 | `5dfc37cd` | deadline checked after the final root poll |
| PR81 | `a13a43d4` | endpoint and option-file validation; N1a manifest |
| PR82 | `02a042a7` | stderr omitted from errors; escaped secret forms scrubbed; N1a hard-failure precedence |
| PR83 | this branch | N1a evidence shape and log scope; this document |

## 2. Fixture inputs (all operator-provided, all disposable)

1. A fresh install built from the exact tuple (section 1), with its build tree (`--build-dir`).
2. A build manifest (`--build-manifest`) recording the clean tuple, the binary build-IDs, `conf_dir` and
   the `etc/**/*.dist` SHA-256s.
3. A dedicated, disposable MySQL or MariaDB instance:
   - an identity record (`--expect-db-identity`): flavor, UUID (MySQL) or null (MariaDB), hostname, port,
     datadir, server_id, account, the exact grant allowlist on `<prefix>\_` schemas, and isolation evidence;
   - no global grants.
4. A protected password file (`--mysql-password-file`: mode 600, owned by the operator, one line, fictional or
   disposable only), and `--mysql 127.0.0.1;<port>;<user>`.
5. A DBC directory for the tuple. The runner writes header-only map stubs.
6. Free fixture ports, 13724 and 18085 by default.
7. `--isolated-fixture` and a reviewed `--expected-cap`.

Run `--preflight-only` first and keep its JSON report.

## 3. What can run, and what it needs

| Case set | New runtime change needed | Needs a native tester | Notes |
|---|---|---|---|
| `--preflight-only` | no | yes (real install and database) | Write-free. Refuses on any identity, manifest, port or tuple mismatch |
| Baseline cases (9) | no | yes | Alt-bot refusals, capped run, over-cap strip, full bags, authority. The startup gate must pass first |
| `--stranger-cases` (4) | no | yes | F14 preflight required |
| `--bis-phase` | no | yes | A separate fresh enabled-BiS fixture; not release acceptance |
| **N1a** (dead bot, NotReady) | **no**: stock `.die` | yes, plus a reviewed **death-covering evidence** method | DEFINED / NOT EXECUTED. Not wired into `Runner.cases()`. See below |
| **N1b** (real quarantine) | **yes**: Core and Playerbots fixture seams | yes | **DESIGN ONLY** (`tests/PB79_QUARANTINE_FIXTURE_DESIGN.md`). Blocked until its scope is approved and the seams are reviewed |

**N1a: what still has to exist before it can give a PASS:**
- an operator step for `.die` on the bot;
- a read-only alive probe before and after the command;
- `covering_execution`: reviewed evidence that the bot was dead when the queued world operation ran. Without it,
  the verdict is INCONCLUSIVE;
- the three evidence sets in the runner's snapshot shape: inventory `rows` and `mail` (from
  `Fixture.inventory`), equipped `durability` (needs a read-only query to be added), and a log window scoped
  by `Fixture.log_size` offsets.

  Missing, null, empty or malformed evidence gives INCONCLUSIVE. Any observed change gives FAIL.
- **Legacy fallback:** without the executor API, `Ready()` is always true, so a NotReady result is impossible.
  N1a reports that as unverified, not as proof.

## 4. Still blocked, outside this chain

- Durable per-command receipts and nonces.
- Database readback of the applied batch: the Core readback lane (Core129/Core130) is dormant and not in this
  tuple.
- Shutdown persistence, native ammo, off-hand and effects.
- The Core durability guard (Core120) is not in this tuple. PR74's gate is independent of it.
- The race after the startup gate returns, between the gate and the first client connection, is documented and
  can't be closed in user space.
- Server log files aren't rewritten. A split copy of a secret in a server log can't be scrubbed.

## 5. Defaults kept

AutoGear and paid features stay OFF outside the disposable fixture's own config. There are no global grants,
no forced quarantine, and no release, reset or bypass authority. Nothing is merged into a release branch.
