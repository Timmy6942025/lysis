#!/usr/bin/env bash
# build_baseline.sh — build ./lysis targeting the ARMv8.0-A baseline.
#
# The Blood compiler passes -mcpu=apple-m1 by default on macOS, which lets clang emit
# ARMv8.1+/v8.3 instructions (LSE atomics, RCpc loads) in libblood_rt and Blood-compiled
# code. BLOOD_CPU overrides the -mcpu value; generic+simd keeps NEON/AdvSIMD (v8.0-A)
# and disables LSE, RCpc, dotprod, crypto, etc. The C shims in src/ffi/*.c carry the
# LYSIS_ARM64_BASELINE target attribute (src/ffi/arm64_baseline.h) independently.
#
# Usage: tools/build_baseline.sh [blood build args...]
# Then:  tools/check_armv8_baseline.sh ./lysis

set -euo pipefail
cd "$(dirname "$0")/.."

export PATH="$HOME/.blood/bin:$PATH"
export BLOOD_CPU="${BLOOD_CPU:-generic+simd}"

blood build "$@"
exec bash tools/check_armv8_baseline.sh ./lysis
