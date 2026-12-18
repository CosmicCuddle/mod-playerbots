#!/usr/bin/env bash
# Isolated standalone tests only; never builds or installs worldserver.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root"
base=91e6a004e8405f9ba9b34aa40bcaabf5f2cfeda1
git cat-file -e "$base^{commit}"
git diff --quiet "$base" -- src tests || { echo "Unexpected source/test drift from validated input; stop." >&2; exit 1; }
jobs="${JOBS:-8}"
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || { echo "Invalid JOBS" >&2; exit 1; }
compiler="${CXX:-g++}"
standard="${CXX_STANDARD:-c++17}"
out="$(mktemp -d "${TMPDIR:-/tmp}/dynbuff-policy-XXXXXX")"
printf 'Results: %s\nCommit: %s\n' "$out" "$(git rev-parse HEAD)"
"$compiler" --version | head -n 1
shopt -s nullglob
tests=(tests/dynamic_pass_by_buff_*_test.cpp)
if [[ "${#tests[@]}" != 12 ]]; then echo "Expected 12 tests; stop." >&2; exit 1; fi
export out compiler standard
printf '%s\0' "${tests[@]}" | xargs -0 -n1 -P "$jobs" bash -c '
  set -euo pipefail
  src="$1"; name="$(basename "$src" .cpp)"
  if "$compiler" -std="$standard" -Wall -Wextra -Werror -pedantic -UNDEBUG -pthread "$src" -o "$out/$name" >"$out/$name.compile.log" 2>&1; then
    if "$out/$name" >"$out/$name.run.log" 2>&1; then
      printf "PASS %s\n" "$name"
    else
      printf "RUN FAIL %s\n" "$name" >&2; cat "$out/$name.run.log" >&2; exit 1
    fi
  else
    printf "COMPILE FAIL %s\n" "$name" >&2; cat "$out/$name.compile.log" >&2; exit 1
  fi
' _
printf 'All 12 standalone tests passed; logs retained in %s\n' "$out"
