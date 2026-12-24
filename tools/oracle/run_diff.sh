#!/usr/bin/env bash
# run_diff.sh — Gate G1.1 differential gate: lysis vs the x86-64 oracles.
#
#   tools/oracle/run_diff.sh [options]
#
# Two complementary differential checks share this runner:
#   --snippets  W1-17 in-process corpus: regenerate the Rosetta snippet fixture
#               (49 snippets) + decoder-vector TSV (610 vectors) and run
#               `blood test tests/differential` (snippet + vector fixtures).
#   --kernels   W0-2 43-kernel ELF corpus: build tests/differential/kernels into
#               tests/differential/build and compare `lysis run <elf>` stdout and
#               exit code with tests/differential/expected/<name>.{out,rc}.
#   --all       both (default; kernels are skipped with a note if no lysis binary).
#
# Options:
#   --lysis PATH     lysis binary for the kernel corpus (default: $LYSIS or `lysis` in PATH)
#   --build          (re)build corpus ELFs with tools/cross/cross_build.sh (no oracle run)
#   --gen            regenerate expected outputs from the QEMU oracle (needs qemu)
#   --kernel PATTERN only run kernels whose name matches the glob
#   --timeout SEC    per-kernel timeout in seconds (default 60)
#   --verbose        show kernel stdout diff on failure
#   --list           list the 43 kernel names and exit
#   --no-regen       with --snippets: use the checked-in fixtures, only run blood test
#
# Kernel output: one PASS/FAIL/SKIP line per kernel, then
#   isa-differential-pass: <passed>/<total> (<pct>%)
# Exit status 0 iff every selected kernel passes (and the snippet/vector tests pass).
set -u
export PATH="$HOME/.blood/bin:$PATH"

HERE="$(cd "$(dirname "$0")" && pwd)"                 # tools/oracle
ROOT="$(cd "$HERE/../.." && pwd)"                     # repo root
KDIR="$ROOT/tests/differential/kernels"
BUILD="$ROOT/tests/differential/build"
EXP="$ROOT/tests/differential/expected"
CROSS="$ROOT/tools/cross/cross_build.sh"
LYSIS="${LYSIS:-lysis}"
MODE="all"; MODE_SET=0
DO_BUILD=0; DO_GEN=0; FILTER=""; TIMEOUT=60; VERBOSE=0; LIST=0; NO_REGEN=0
while [ $# -gt 0 ]; do
  case "$1" in
    --lysis) LYSIS="$2"; shift ;;
    --kernels) MODE="kernels"; MODE_SET=1 ;;
    --snippets) MODE="snippets"; MODE_SET=1 ;;
    --all) MODE="all"; MODE_SET=1 ;;
    --build) DO_BUILD=1 ;;
    --gen) DO_GEN=1 ;;
    --kernel) FILTER="$2"; shift ;;
    --timeout) TIMEOUT="$2"; shift ;;
    --verbose) VERBOSE=1 ;;
    --list) LIST=1 ;;
    --no-regen) NO_REGEN=1 ;;
    -h|--help) sed -n '2,29p' "$0"; exit 0 ;;
    *) echo "run_diff: unknown option $1" >&2; exit 2 ;;
  esac
  shift
done

kernels=()
for f in "$KDIR"/*.c "$KDIR"/*.S; do
  [ -f "$f" ] || continue
  n="$(basename "$f")"; n="${n%.*}"
  if [ -n "$FILTER" ]; then case "$n" in $FILTER) ;; *) continue ;; esac; fi
  kernels+=("$n")
done
if [ "${#kernels[@]}" -eq 0 ]; then
  echo "run_diff: no kernels match '${FILTER}'" >&2
  exit 2
fi
if [ "$LIST" = 1 ]; then printf '%s\n' "${kernels[@]}"; exit 0; fi

run_snippets() {
  cd "$ROOT" || return 1
  if [ "$NO_REGEN" = 0 ]; then
    python3 tools/oracle/gen_corpus.py || return 1
    python3 tools/oracle/gen_vectors.py || return 1
  fi
  blood test tests/differential --show-output || return 1
  echo "--- differential summary (tests/differential/fixtures/lysis_state.txt) ---"
  tail -n 1 tests/differential/fixtures/lysis_state.txt
  echo "--- decoder vectors summary (tests/differential/fixtures/vectors_lysis.txt) ---"
  tail -n 1 tests/differential/fixtures/vectors_lysis.txt
}

run_kernels() {
  mkdir -p "$BUILD" "$EXP"
  if [ "$DO_GEN" = 1 ]; then
    for n in "${kernels[@]}"; do
      src="$KDIR/$n.c"; [ -f "$src" ] || src="$KDIR/$n.S"
      "$CROSS" --run --oracle qemu --quiet "$src" "$BUILD" >/dev/null 2>&1 || { echo "GEN FAILED $n" >&2; continue; }
      cp "$BUILD/$n.elf.out" "$EXP/$n.out"; cat "$BUILD/$n.elf.rc" > "$EXP/$n.rc"
    done
  fi
  if [ "$DO_BUILD" = 1 ]; then
    for n in "${kernels[@]}"; do
      src="$KDIR/$n.c"; [ -f "$src" ] || src="$KDIR/$n.S"
      [ -f "$BUILD/$n.x86_64-linux.elf" ] || "$CROSS" --no-macho --quiet "$src" "$BUILD" >/dev/null 2>&1 || echo "BUILD FAILED $n" >&2
    done
  fi
  pass=0; total=0
  for n in "${kernels[@]}"; do
    elf="$BUILD/$n.x86_64-linux.elf"
    exp="$EXP/$n.out"; exprc="$EXP/$n.rc"
    if [ ! -f "$elf" ]; then echo "SKIP $n (no ELF; run with --build)"; continue; fi
    if [ ! -f "$exp" ]; then echo "SKIP $n (no expected output; run with --gen)"; continue; fi
    total=$((total+1))
    out="$(mktemp "${TMPDIR:-/tmp}/lysis-diff.XXXXXX")"
    err="$(mktemp "${TMPDIR:-/tmp}/lysis-diff.XXXXXX")"
    if command -v timeout >/dev/null 2>&1; then
      timeout -s KILL "$TIMEOUT" "$LYSIS" run "$elf" >"$out" 2>"$err"; rc=$?
    else
      "$LYSIS" run "$elf" >"$out" 2>"$err"; rc=$?
    fi
    want_rc="$(cat "$exprc")"
    if cmp -s "$out" "$exp" && [ "$rc" = "$want_rc" ]; then
      echo "PASS $n"; pass=$((pass+1))
    else
      echo "FAIL $n (rc=$rc want=$want_rc)"
      if [ "$VERBOSE" = 1 ]; then
        diff <(cat "$exp") <(cat "$out") | head -8 | sed 's/^/    /'
        head -5 "$err" | sed 's/^/    err: /'
      fi
    fi
    rm -f "$out" "$err"
  done
  pct=0
  [ "$total" -gt 0 ] && pct=$(( pass * 1000 / total ))
  echo "isa-differential-pass: $pass/$total ($((pct/10)).$((pct%10))%)"
  [ "$pass" = "$total" ] && [ "$total" != 0 ]
}

have_lysis() { command -v "$LYSIS" >/dev/null 2>&1 || [ -x "$LYSIS" ]; }

rc=0
if [ "$MODE" = "snippets" ] || [ "$MODE" = "all" ]; then
  run_snippets || rc=1
fi
if [ "$MODE" = "kernels" ] || [ "$MODE" = "all" ]; then
  if ! have_lysis; then
    echo "run_diff: lysis binary not found ($LYSIS). Build it or pass --lysis PATH." >&2
    if [ "$MODE" = "kernels" ] || [ "$MODE_SET" = 1 ]; then exit 127; fi
  elif ! run_kernels; then
    rc=1
  fi
fi
exit "$rc"
