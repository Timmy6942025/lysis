#!/bin/bash
# run.sh — Gate 3.1 verification: run the x86-64 Linux SDL2 / OpenGL / Vulkan samples
# under `lysis run` and natively, compare rendered pixels and fps, and report peak RSS.
#   tools/gfx/linux/run.sh [--frames N] [--reps N] [--build]
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
LYSIS="${LYSIS:-$ROOT/lysis}"
OUT="$HERE/out"
FRAMES=600
REPS=1
BUILD=0
while [ $# -gt 0 ]; do
  case "$1" in
    --frames) FRAMES="$2"; shift 2 ;;
    --reps) REPS="$2"; shift 2 ;;
    --build) BUILD=1; shift ;;
    *) echo "unknown argument $1" >&2; exit 2 ;;
  esac
done
if [ "$BUILD" = 1 ]; then bash "$HERE/build.sh" >/dev/null || exit 1; fi
pass=0; total=0
fps_of() { printf '%s\n' "$1" | sed -n 's/^RESULT .*fps_x100=\([0-9]*\).*/\1/p' | head -1; }
pix_of() { printf '%s\n' "$1" | sed -n 's/^PIXEL //p' | head -1; }
rss_of() { printf '%s\n' "$1" | sed -n 's/^ *\([0-9][0-9]*\)  maximum resident set size/\1/p' | head -1; }

run_case() { # $1 = binary name, $2 = extra args
  local name="$1" args="${2:-}"
  local nat_out lys_out
  nat_out="$(/usr/bin/time -l "$OUT/${name}_native" $args --frames "$FRAMES" 2>&1)"
  local nat_rss
  nat_rss="$(printf '%s\n' "$nat_out" | grep 'maximum resident set size' | awk '{print $1}')"
  lys_out="$(/usr/bin/time -l "$LYSIS" run "$OUT/$name" $args --frames "$FRAMES" 2>&1)"
  local lys_rss
  lys_rss="$(printf '%s\n' "$lys_out" | grep 'maximum resident set size' | awk '{print $1}')"
  local nf lf np lp
  nf="$(fps_of "$nat_out")"; lf="$(fps_of "$lys_out")"
  np="$(pix_of "$nat_out")"; lp="$(pix_of "$lys_out")"
  total=$((total + 1))
  local ok=0
  [ -n "$nf" ] && [ -n "$lf" ] && [ "$lf" -gt 0 ] && [ "$np" = "$lp" ] && [ -n "$np" ] && ok=1
  # near-native threshold: >= 85% of native fps (gate "near native")
  local pct=0
  if [ "$nf" -gt 0 ]; then pct=$(( lf * 100 / nf )); fi
  local trss=0
  if [ -n "$lys_rss" ] && [ -n "$nat_rss" ]; then trss=$(( (lys_rss - nat_rss) / 1024 )); fi
  local startrss
  startrss="$(printf '%s\n' "$lys_out" | sed -n 's/^RSS_KIB start=\([0-9]*\).*/\1/p' | head -1)"
  echo "CASE $name: lysis_fps=$((lf / 100)) native_fps=$((nf / 100)) ratio=${pct}% pixel=$lp native_pixel=$np peak_rss_kib=lysis:${lys_rss:-?}/native:${nat_rss:-?} translator_delta_mib=${trss} guest_entry_rss_kib=${startrss:-?}"
  if [ "$ok" = 1 ] && [ "$pct" -ge 85 ]; then
    pass=$((pass + 1)); echo "PASS $name"
  else
    echo "FAIL $name"
  fi
}

for r in $(seq 1 "$REPS"); do
  echo "== rep $r (frames=$FRAMES) =="
  pass=0; total=0
  run_case sdl_render ""
  run_case sdl_gl ""
  run_case vk_linux "--novsync"
  echo "linux-gfx-pass: $pass/$total"
done
