#!/usr/bin/env bash
# check_armv8_baseline.sh — verify a lysis binary contains no instructions beyond ARMv8.0-A.
#
# Disassembles the binary (C shims, Blood runtime, lysis code) and flags any mnemonic
# from ARMv8.1+ or an optional extension outside the v8.0-A baseline (LSE atomics,
# RCpc loads, pointer auth, dotprod/fp16fml/rdm, SHA3/SHA512/SM3/SM4, CRC32, AES/SHA1/SHA256,
# PMULL, SVE/SME, MTE, BTI, ...), SVE/SME register operands, and v8.1+ system registers.
# JIT-emitted code is covered by the translate_mem tests (LSE gated on lysis_host_has_lse,
# LL/SC fallback).
#
# Usage: tools/check_armv8_baseline.sh [binary]   (default: ./lysis)
# Exit: 0 clean, 1 hits found, 2 usage/tool error.

set -euo pipefail

bin="${1:-./lysis}"
if [ ! -f "$bin" ]; then
    echo "check_armv8_baseline: no such file: $bin" >&2
    exit 2
fi

objdump="${OBJDUMP:-}"
if [ -z "$objdump" ]; then
    if command -v llvm-objdump >/dev/null 2>&1; then
        objdump="llvm-objdump"
    elif command -v xcrun >/dev/null 2>&1 && xcrun --find llvm-objdump >/dev/null 2>&1; then
        objdump="$(xcrun --find llvm-objdump)"
    elif [ -x "$HOME/.homebrew/opt/llvm@21/bin/llvm-objdump" ]; then
        objdump="$HOME/.homebrew/opt/llvm@21/bin/llvm-objdump"
    elif command -v aarch64-linux-gnu-objdump >/dev/null 2>&1; then
        objdump="aarch64-linux-gnu-objdump"
    elif command -v objdump >/dev/null 2>&1; then
        objdump="objdump"
    else
        echo "check_armv8_baseline: no objdump found (set OBJDUMP=...)" >&2
        exit 2
    fi
fi

tmp="$(mktemp)"
trap 'rm -f "$tmp"' EXIT
if ! "$objdump" -d --no-show-raw-insn "$bin" > "$tmp" 2>/dev/null; then
    if ! "$objdump" -d "$bin" > "$tmp" 2>/dev/null; then
        echo "check_armv8_baseline: $objdump failed on $bin" >&2
        exit 2
    fi
fi

python3 - "$bin" "$tmp" <<'PY'
import os
import re
import sys

bin_path, dis_path = sys.argv[1], sys.argv[2]

v81 = r'(cas|ldadd|swp|ldclr|ldeor|ldset|ldsmax|ldsmin|ldumax|ldumin|stadd|stclr|steor|stset|stsmax|stsmin|stumax|stumin)'
rcpc = r'(ldapr|ldaprb|ldaprh|ldlar|ldlarb|ldlarh|stllr|stllrb|stllrh)'
rcpc2 = r'(ldapur|ldapurb|ldapurh|ldapursb|ldapursh|ldapursw|stlur|stlurb|stlurh)'
pac = r'(pacia|pacib|pacda|pacdb|autia|autib|autda|autdb|paciza|pacizb|pacdza|pacdzb|autiza|autizb|autdza|autdzb|xpaci|xpacd)'
v82 = r'(sdot|udot|usdot|fmlal|fmlal2|fmlsl|fmlsl2|sqrdmlah|sqrdmlsh|sqdmlal|sqdmlsl|bfcvt|bfdot|bfmmla|bfmlalb|bfmlalt|smmla|ummla|usmmla|eor3|rax1|xar|bcax|sha512|sha3|sm3|sm4)'
v83 = r'(fcmla|fjcvtzs|ldraa|ldrab)'
v85 = r'(frint32x|frint32z|frint64x|frint64z|bti)'
crypto = r'(crc32|aese|aesd|aesmc|aesimc|sha1|sha256|pmull)'
mte = r'(irg|gmi|addg|subg|ldg|stg|st2g|stzg|stz2g|ldgm|stgm|stzgm|ldzgm)'
sve = r'(ptrue|pfalse|whilelo|whilels|movprfx|addvl|rdvl|incb|inch|incw|incd|decb|dech|decw|decd|ld1b|ld1h|ld1w|ld1d|st1b|st1h|st1w|st1d|ldnt1b|ldnt1h|ldnt1w|ldnt1d|stnt1b|stnt1h|stnt1w|stnt1d|ld1rqb|ld1rqh|ld1rqw|ld1rqd|ld1rob|ld1roh|ld1row|ld1rod|ld1sb|ld1sh|ld1sw|ld1rb|ld1rh|ld1rw|ld1rd|ld1rsb|ld1rsh|ld1rsw|ld2b|ld2h|ld2w|ld2d|st2b|st2h|st2w|st2d|ld3b|ld3h|ld3w|ld3d|st3b|st3h|st3w|st3d|ld4b|ld4h|ld4w|ld4d|st4b|st4h|st4w|st4d|ld64b|st64b|st64bv|st64bv0|rprfm|psel|addha|addva|smstart|smstop)'
pat = re.compile(r'^(%s[a-z0-9]*|%s[a-z0-9]*|%s[a-z0-9]*|%s[a-z0-9]*|%s(\.[a-z0-9]+)?|%s(\.[a-z0-9]+)?|%s(\.[a-z0-9]+)?|%s[a-z0-9]*|%s(\.[a-z0-9]+)?|%s[a-z0-9]*)$' % (v81, rcpc, rcpc2, pac, v82, v83, v85, crypto, sve, mte))
sysreg_pat = re.compile(r'\b(pan|uao|dit|tco|allint|pm|id_aa64isar[12]_el1|id_aa64pfr1_el1|id_aa64mmfr2_el1|id_aa64zfr0_el1|id_aa64smfr0_el1|zcr_el[12]|smcr_el[12]|svcr|tpidr2_el0|gcr_el1|rgsr_el1|tfsr_el[01]|tfsre0_el1|scxtnum_el0|prctl)\b')
sysop_pat = re.compile(r'\b(cvap|cvadp|nxs)\b')

sym = None
hits = {}
total = 0
with open(dis_path, 'r', errors='replace') as f:
    for line in f:
        m = re.match(r'^[0-9a-f]+ <(.+)>:', line)
        if m:
            sym = m.group(1)
            continue
        m = re.match(r'^\s*[0-9a-f]+:\s+([a-z0-9_.]+)(.*)', line)
        if not m:
            continue
        mn, ops = m.group(1), m.group(2)
        bad = bool(pat.match(mn)) or bool(re.search(r'\b[zp][0-9]+\b', ops))
        if not bad and mn in ('mrs', 'msr'):
            bad = bool(sysreg_pat.search(ops))
        if not bad and mn in ('dc', 'ic', 'tlbi', 'at', 'sys'):
            bad = bool(sysop_pat.search(ops))
        if bad:
            total += 1
            d = hits.setdefault(sym or '<unknown>', {})
            d[mn] = d.get(mn, 0) + 1

size = os.path.getsize(bin_path)
if total == 0:
    print('check_armv8_baseline: %s (%d bytes)' % (bin_path, size))
    print('OK: no instructions beyond ARMv8.0-A')
    sys.exit(0)

print('check_armv8_baseline: %s (%d bytes)' % (bin_path, size))
for s in sorted(hits):
    parts = ', '.join('%s x%d' % (k, v) for k, v in sorted(hits[s].items()))
    print('  %s: %s' % (s, parts))
print('FAIL: %d beyond-ARMv8.0-A instruction(s) in %s' % (total, bin_path))
sys.exit(1)
PY
