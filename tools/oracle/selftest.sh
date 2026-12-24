#!/bin/bash
# selftest.sh — verify each x86-64 execution oracle on this Mac with a real test.
#
#   tools/oracle/selftest.sh
#
# Checks:
#   1. Rosetta 2: builds fib(40) + an AVX2 SIMD kernel as x86-64 Mach-O
#      (`clang -arch x86_64`), runs with `arch -x86_64`, compares to native arm64.
#   2. qemu-system-x86_64: builds the same kernels as static x86-64 Linux ELF,
#      runs in the minimal VM (tools/oracle/qemu_run.sh), compares output.
#   3. Docker linux/amd64: probes the daemon (non-fatal if unavailable).
# Prints PASS/FAIL per oracle and exits non-zero if Rosetta or qemu fails.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
CROSS="$ROOT/tools/cross/cross_build.sh"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/lysis-selftest.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT
fail=0

cat > "$TMP/fib.c" <<'EOF'
#include "rt.h"
__attribute__((noinline)) static u64 fib(u64 n){ return n<2 ? n : fib(n-1)+fib(n-2); }
int rt_main(void){ rt_dec("fib40", fib(40)); return 0; }
EOF
cat > "$TMP/simd.c" <<'EOF'
#include "rt.h"
#if defined(__x86_64__)
#include <immintrin.h>
__attribute__((noinline,target("avx2"))) static u64 sum8(const u32*p,int n){
 __m256i acc=_mm256_setzero_si256();
 for(int i=0;i+8<=n;i+=8){ __m256i v=_mm256_loadu_si256((const __m256i*)(p+i)); acc=_mm256_add_epi32(acc,_mm256_mullo_epi32(v,v)); }
 u32 o[8]; _mm256_storeu_si256((__m256i*)o,acc);
 u64 s=0; for(int i=0;i<8;i++) s+=o[i]; for(int i=n&~7;i<n;i++) s+=(u64)p[i]*p[i];
 return s;
}
#else
static u64 sum8(const u32*p,int n){ u64 s=0; for(int lane=0;lane<8;lane++){ u32 a=0; for(int i=lane;i<n;i+=8) a+=(u32)(p[i]*p[i]); s+=a; } return s; }
#endif
int rt_main(void){ u32 buf[4096]; for(int i=0;i<4096;i++) buf[i]=(u32)(i*2654435761u); rt_dec("simd", sum8(buf,4096)); return 0; }
EOF
cp "$ROOT/tools/cross/rt.h" "$TMP/rt.h"

echo "== Rosetta 2 (x86-64 Mach-O) =="
for k in fib simd; do
  if clang -arch x86_64 -O2 -mno-red-zone -Wl,-e,__start -L"$(xcrun --show-sdk-path)/usr/lib" -lSystem -I"$TMP" -o "$TMP/$k.macho" "$TMP/$k.c" 2>"$TMP/$k.err"; then
    out="$(arch -x86_64 "$TMP/$k.macho")"; rc=$?
    clang -O2 -Wl,-e,__start -L"$(xcrun --show-sdk-path)/usr/lib" -lSystem -I"$TMP" -o "$TMP/$k.arm64" "$TMP/$k.c" 2>/dev/null
    nat="$("$TMP/$k.arm64")"
    if [ "$out" = "$nat" ] && [ $rc -eq 0 ]; then echo "PASS rosetta $k: $out"; else echo "FAIL rosetta $k: x86=[$out]($rc) native=[$nat]"; fail=1; fi
  else
    echo "FAIL rosetta $k: build failed"; head -2 "$TMP/$k.err"; fail=1
  fi
done

echo "== qemu-system-x86_64 (x86-64 Linux ELF) =="
if [ ! -x "$HOME/.homebrew/bin/qemu-system-x86_64" ]; then echo "SKIP qemu (not installed)"; else
  for k in fib simd; do
    if "$CROSS" --no-macho --quiet "$TMP/$k.c" "$TMP/build" 2>"$TMP/$k.elf.err" && [ -f "$TMP/build/$k.x86_64-linux.elf" ]; then
      out="$("$HERE/qemu_run.sh" "$TMP/build/$k.x86_64-linux.elf")"; rc=$?
      nat="$("$TMP/$k.arm64")"
      if [ "$out" = "$nat" ] && [ $rc -eq 0 ]; then echo "PASS qemu $k: $out"; else echo "FAIL qemu $k: elf=[$out]($rc) native=[$nat]"; fail=1; fi
    else
      echo "FAIL qemu $k: ELF build failed"; head -2 "$TMP/$k.elf.err"; fail=1
    fi
  done
fi

echo "== Docker linux/amd64 =="
D=/usr/local/bin/docker
if [ -x "$D" ] && [ -S "$HOME/.docker/run/docker.sock" ] && timeout 10 "$D" version >/dev/null 2>&1; then
  r="$(timeout 60 "$D" run --rm --platform linux/amd64 alpine:3.20 uname -m 2>&1)"
  [ "$r" = "x86_64" ] && echo "PASS docker linux/amd64: uname -m -> $r" || { echo "FAIL docker: $r"; fail=1; }
else
  echo "SKIP docker (daemon not responding; qemu is the ELF oracle)"
fi
exit $fail
