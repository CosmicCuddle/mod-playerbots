# CS01 review: Vanilla raid ammunition acceptance
Date: 2026-12-04. Review-only; no runtime code, feature activation, migration, CI dispatch or production action authorized.

## Frozen release tuple
| Component | Exact revision |
|---|---|
| Core | c748fe789af005e0911134bfcc89e49ad9955d16 |
| Playerbots | d4652b5529fbda32ba46026fc409fa5d1dee04b5 |
| IP | fa8609ba4443cd243f098227853b62d83c1f58f5 |
| World Party Scaling | 36ad573c0ee22e24abf3f48b6e40c4bc360ec8e8 |
| Character Services | f43bc2c98aa7a291b673158fd578be304607b5e1 |
| Naxx | 1c4e35109b9c05f713767e86ea758823f23b3482 |

This review branch is not a build input. Grok's existing build remains frozen. AutoGear drafts are not release dependencies. Do not modify the installed gear-upgrade configuration to make a test pass.

## Newly confirmed source path
At exact Playerbots d4652b55:
- `src/Ai/Base/Trigger/GenericTriggers.cpp:675–684`: selected nonzero ammo delegates to ItemCountTrigger; zero selected ID with compatible stock activates the trigger.
- `src/Ai/Base/Trigger/GenericTriggers.cpp:366`: ItemCountTrigger queries "item count" with its qualifier.
- `src/Ai/Class/Hunter/HunterTriggers.h:68–79`: Hunter no-ammo and has-ammo share the "ammo" qualifier, threshold 1.
- `src/Ai/Base/Value/ItemCountValue.cpp:11–32`: inventory count sums stacks returned by InventoryAction::parseItems.
- `src/Ai/Base/Actions/InventoryAction.cpp:291–299`: "ammo" delegates to FindAmmoVisitor with equipped weapon subclass, not an explicit selected-ID filter at this layer. Verify the visitor body before claiming counts are selected-only or aggregate; the visitor implementation was not located in this review.
- `src/Ai/Class/Hunter/Strategy/GenericHunterStrategy.cpp:61` and `GenericHunterNonCombatStrategy.cpp:24`: both no-ammo paths schedule "equip upgrades packet action".
- `src/Ai/Base/Actions/EquipAction.cpp:369–408`: global automatic gear upgrade setting gates this action for non-random bots; it scans general inventory upgrades.
- `src/Ai/Base/Value/ItemUsageValue.cpp:481–502`: lower DPS ammo refuses EQUIP while a higher-DPS selected template exists, irrespective of selected count. Core Spell.cpp:8046–8050 can clear the compatible depleted selected ID on a failed cast, but actual trigger/cast ordering remains unverified.
- Item usage classification can fall through to vendor/AH, and automatic sell/destroy paths consult these classifications. Actual strategy and disposal execution not demonstrated.

## Acceptance matrix (disposable realm only, after separate authorization)
Record PASS/FAIL/NOT RUN for each case, exact pins, actual effective configs, selected ID before/after, per-item counts in accessible inventory, ranged weapon, observed successful shots and unrelated gear/inventory deltas. No private character identifiers or credentials in public records.

| ID | Case | Required observation |
|---|---|---|
| A01 | Bow, valid existing Doomshot; command with raid/premium opt-ins | Total targets 600/2200; no deletion of existing items |
| A02 | Crossbow, same eligible items | Arrow parity |
| A03 | Gun, existing Miniature Cannon Balls; command with raid/premium opt-ins | Bullet parity; 600/2200; no arrows granted |
| A04 | Premium disabled, absent, not selected, incompatible, or item validation fails | No premium duplication; eligible standard supply only |
| A05 | Repeat command with full targets or existing excess | No excess grants or removal |
| A06 | Full/mixed/small quiver, no compatible container | No spill or eviction; accurate partial/skip report |
| A07 | Selected premium with 1 remaining and standard backup stocked; auto-equip enabled | Use final premium; select valid backup; resume successful ranged shots |
| A08 | Repeat A07 with general auto-equip disabled | Same ammo outcome if ammo-only fallback is required; no general equipment changes. If current release fails, record failure rather than enable the global option |
| A09 | Selected ID zero; matching stocked backup | Select compatible ammo without changing any weapon/gear |
| A10 | Wrong-type ammo, broken weapon, no stock, invalid ammo | No invalid selection or free replenishment |
| A11 | Stocked premium plus standard backup; ordinary automated vendor handling | No automatic disposal of intended reserve |
| A12 | Same with bag pressure, smart destroy and eligible auction handling | No automatic disposal of intended reserve |
| A13 | Explicit owner-directed sell/trade/removal | Do not silently override approved manual control; if proposed protection changes it, return to owner |
| A14 | Human, unrelated random bot, other class, wrong phase/level | No new automatic grant/protection scope |
| A15 | Raid prep disabled, dungeon prep, all seven instance profiles plus Kazzak/Azuregos | Existing dungeon behavior unchanged; explicit scopes and default-off switches respected |
| A16 | Relog, raid leave, boss death, group change, changed weapon | No stale or inappropriate protection; no background replenishment |
| A17 | Scholomance key 13873 loot/roll paths | Human can manually loot, bot leaves key alone; ordinary loot remains unchanged |

World Boss: separate owner decision on aura cleanup across profile changes and death cooldown reset. Test legitimate pre-existing auras, existing legacy instance cleanup, natural outdoor expiry, group/range/phase transitions, ordinary unrelated death and genuine wipe; no automatic timed applications. Do not alter established instance death-reset behavior by accident.

## Candidate fix boundary, not yet implementation
If failure is reproduced, design a narrow ammo-only path that checks compatible usable inventory and current selected stock, never chooses unrelated equipment, and does not buy, create or refill items. Do not route through the general upgrade action merely to bypass its global flag. Retention must account for relevant automatic disposition routes, not merely one classification call. A permanent blanket retention rule for all Hunters or all projectiles is not approved. Owner review is needed for exact scope/lifetime and manual disposal semantics. Separate draft branch, negative controls, native build and gameplay validation are required for any changed runtime revision.

Existing isolated characterization fixtures are evidence of source-level behavior, not acceptance. No merge or deployment until exact release candidate and rollback plan are reviewed.
