# AutoGear v1.0 — no manual item-level selection

Owner: CosmicCuddle. Decision: https://github.com/CosmicCuddle/Naxxramas-Server-Coordination/issues/68#issuecomment-7445220808

Parent PB86 bc80d1fd0ca2d4707bcf4002168519b163a1ad41 (isolated AutoGear acceptance branch, not stable). Reject manually typed item levels even with IP cap disabled, without changing config limits, master caps, progression tables or ordinary non-command factory callers. Preserve named quality/reset/match syntax as previously supported. BiS accepts only empty or horizontal-whitespace arguments. No GM exemption.

The shared argument policy rejects ASCII digits in normal command arguments; the existing named-option parsers still reject unsupported digit-free syntax. Legacy normal/BiS action guards, actual queued world execution, common command parser and route, and explicit numeric execution-form rejection provide separate admission checks. Removed legacy numeric conversion branches rather than relying only on a clamp. Queued command recognition remains unchanged to prevent fallback; the real world-plan entry refuses the argument before taking the per-bot execution guard or touching inventory. Existing internal item-level caps and tier sync remain available to non-command paths.

Executed exact argument header blob 148b6f8f2e0b56da753d67a80cfb9aa469c8abdc and fixture blob b8ea5c9d92330cadc155f5547a4045f6f9114b0a on GCC and Clang, C++20, both O0 and O2/NDEBUG, strict warnings and UBSan. 1,600,046 checks per configuration, 6,400,184 repeated checks, zero failures. Includes every integer 0..100000, leading zero, signs, whitespace, reset, malformed suffixes, huge and mixed values, plus named word preservation and blank BiS. Reproduce:
```sh
g++ -std=c++20 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Isrc/Bot tests/pb59_autogear_no_manual_ilvl.cpp -o /tmp/no-manual-ilvl && /tmp/no-manual-ilvl
```

Updated three existing command fixtures for owner policy. Those full fixtures and native compilation/gameplay have NOT been run in this increment; other historical fixtures, help text, translations and acceptance manifests must be reconciled at composition. Argument-policy checks are not inventory mutation or full dispatcher proof. Feature-on and feature-off runtime routes, aliases, real chat and no-inventory-change require native tests. Preserve existing defaults and stable branches; no SQL, config, DBC, merge or activation. Rollback by dropping isolated draft.
