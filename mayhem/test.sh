#!/usr/bin/env bash
#
# mayhem/test.sh — RUN upstream's test suites built by build.sh:
#   * Lexilla's lexer test suite (lexilla/test/TestLexers), one test per examples/ directory;
#   * the Catch2 unit suites scintilla/test/unit (Document, CellBuffer, RESearch, ...) and
#     lexilla/test/unit (lexlib), counted per Catch2 test case.
# exit 0 = pass. Each lexer directory under lexilla/test/examples is one test: TestLexers styles and
# folds every example file there (incl. CR LF / incremental re-lex variants) and diffs the result
# against the committed .styled / .folded golden files. A directory passes only if TestLexers exits 0
# AND reports lexing at least one file, so a neutered program (no output) fails. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}


RUNNER="$SRC/mayhem/build/test/TestLexers"
SCIUNIT="$SRC/mayhem/build/test/sciUnitTest"
LEXUNIT="$SRC/mayhem/build/test/lexUnitTest"
TOOL="lexilla-testlexers+catch2"
for r in "$RUNNER" "$SCIUNIT" "$LEXUNIT"; do
  [ -x "$r" ] || { echo "test.sh: $r missing — mayhem/build.sh must build it" >&2; emit_ctrf "$TOOL" 0 1 0; exit 1; }
done

passed=0; failed=0
for dir in "$SRC"/lexilla/test/examples/*/; do
  name=$(basename "$dir")
  out=$(cd "$SRC" && "$RUNNER" "$name" 2>&1); rc=$?
  lexed=$(grep -c '^Lexing ' <<<"$out" || true)
  if [ "$rc" -eq 0 ] && [ "$lexed" -gt 0 ]; then
    passed=$((passed + 1))
  else
    failed=$((failed + 1))
    echo "FAIL: $name (exit $rc, $lexed files lexed)"
    printf '%s\n' "$out" | tail -20
  fi
done
echo "TestLexers: $passed passed, $failed failed"

# run_catch2 <label> <binary> — add the Catch2 test-case counts to passed/failed. Catch2 v2 ends
# with "All tests passed (A assertions in N test cases)" or "test cases: N | P passed | F failed".
# A run whose summary can't be read, or that reports no test case, counts as one failure.
run_catch2() {
  local label="$1" bin="$2" out rc sum p f
  out=$("$bin" 2>&1); rc=$?
  if sum=$(grep -Eo 'All tests passed \([0-9]+ assertions? in [0-9]+ test cases?\)' <<<"$out" | tail -1) && [ -n "$sum" ]; then
    p=$(sed -E 's/.* in ([0-9]+) test case.*/\1/' <<<"$sum"); f=0
  elif sum=$(grep -E '^test cases: *[0-9]+' <<<"$out" | tail -1) && [ -n "$sum" ]; then
    p=$(grep -Eo '[0-9]+ passed' <<<"$sum" | grep -Eo '[0-9]+' || echo 0)
    f=$(grep -Eo '[0-9]+ failed' <<<"$sum" | grep -Eo '[0-9]+' || echo 0)
  else
    p=0; f=1
  fi
  if [ "$rc" -ne 0 ] && [ "$f" -eq 0 ]; then f=1; fi
  if [ "$p" -eq 0 ] && [ "$f" -eq 0 ]; then f=1; fi
  echo "$label: $p passed, $f failed (exit $rc)"
  [ "$f" -eq 0 ] || printf '%s\n' "$out" | tail -40
  passed=$((passed + p)); failed=$((failed + f))
}
run_catch2 "scintilla/test/unit" "$SCIUNIT"
run_catch2 "lexilla/test/unit" "$LEXUNIT"

emit_ctrf "$TOOL" "$passed" "$failed" 0
