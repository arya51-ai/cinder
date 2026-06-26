#!/usr/bin/env bash
#
# Cinder test runner.
#
#   tests/*.cin           run, compare stdout against the matching .expected
#   tests/errors/*.cin    run, expect exit code 70 and a stderr substring (.err)
#
# Usage: bash tests/run_tests.sh [path-to-cinder-binary]

set -u

BIN="${1:-build/cinder}"
DIR="$(cd "$(dirname "$0")" && pwd)"

if [ ! -x "$BIN" ]; then
  echo "error: cinder binary not found at '$BIN' (run 'make' first)" >&2
  exit 1
fi

pass=0
fail=0
declare -a failures=()

bold=$'\033[1m'; green=$'\033[32m'; red=$'\033[31m'; dim=$'\033[2m'; rst=$'\033[0m'

echo "${bold}Output tests${rst}"
for cin in "$DIR"/*.cin; do
  exp="${cin}.expected"
  [ -f "$exp" ] || continue
  name="$(basename "$cin" .cin)"

  actual="$("$BIN" "$cin" 2>/dev/null)"
  expected="$(cat "$exp")"

  if [ "$actual" == "$expected" ]; then
    pass=$((pass + 1))
    printf "  ${green}ok${rst}   %s\n" "$name"
  else
    fail=$((fail + 1))
    failures+=("$name")
    printf "  ${red}FAIL${rst} %s\n" "$name"
    echo "${dim}    --- expected ---${rst}"
    printf '%s\n' "$expected" | sed 's/^/    /'
    echo "${dim}    --- actual ---${rst}"
    printf '%s\n' "$actual" | sed 's/^/    /'
  fi
done

echo ""
echo "${bold}Error tests${rst}"
for cin in "$DIR"/errors/*.cin; do
  [ -f "$cin" ] || continue
  errfile="${cin%.cin}.err"
  name="errors/$(basename "$cin" .cin)"

  stderr_out="$("$BIN" "$cin" 2>&1 >/dev/null)"
  code=$?
  want="$(cat "$errfile" 2>/dev/null)"

  if [ "$code" -eq 70 ] && [[ "$stderr_out" == *"$want"* ]]; then
    pass=$((pass + 1))
    printf "  ${green}ok${rst}   %s ${dim}(exit 70)${rst}\n" "$name"
  else
    fail=$((fail + 1))
    failures+=("$name")
    printf "  ${red}FAIL${rst} %s ${dim}(exit %s, wanted substring: %s)${rst}\n" \
      "$name" "$code" "$want"
    printf '%s\n' "$stderr_out" | sed 's/^/    /'
  fi
done

echo ""
echo "────────────────────────────────────"
if [ "$fail" -eq 0 ]; then
  echo "${green}${bold}All $pass tests passed.${rst}"
  exit 0
else
  echo "${red}${bold}$fail failed${rst}, $pass passed."
  printf '  - %s\n' "${failures[@]}"
  exit 1
fi
