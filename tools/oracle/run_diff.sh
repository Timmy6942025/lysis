#!/usr/bin/env bash
# Differential testing gate (G1.1 receipt): regenerate the oracle corpus under Rosetta 2,
# run the lysis differential runner + decoder vector test, and print the pass summary.
set -euo pipefail
cd "$(dirname "$0")/../.."
export PATH="$HOME/.blood/bin:$PATH"

python3 tools/oracle/gen_corpus.py
python3 tools/oracle/gen_vectors.py
blood test tests/differential --show-output

echo "--- differential summary (tests/differential/fixtures/lysis_state.txt) ---"
tail -n 1 tests/differential/fixtures/lysis_state.txt
echo "--- decoder vectors summary (tests/differential/fixtures/vectors_lysis.txt) ---"
tail -n 1 tests/differential/fixtures/vectors_lysis.txt
