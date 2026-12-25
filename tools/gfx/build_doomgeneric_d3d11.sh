#!/bin/sh
# Build doomgeneric with the D3D11 backend (tools/gfx/doomgeneric_d3d11.c) as a Windows
# x86-64 PE32+ that imports d3d11.dll (routed to DXVK under `lysis run`).
#
# Usage: DOOMGEN_DIR=<doomgeneric source dir> OUT=<output dir> sh tools/gfx/build_doomgeneric_d3d11.sh
# DOOMGEN_DIR must contain the doomgeneric sources (doomgeneric/*.c); the backend and shader
# header are copied in from tools/gfx.
set -eu
cd "$(dirname "$0")"
GFX_DIR="$(pwd)"
DOOMGEN_DIR="${DOOMGEN_DIR:-$HOME/.capy/work/lysis-gfx/doomgeneric-w61/doomgeneric}"
OUT="${OUT:-$HOME/.capy/work/lysis-gfx/doomgeneric-w61/build}"
MINGW="${MINGW:-$HOME/.local/llvm-mingw/llvm-mingw-20261215-ucrt-macos-universal/bin}"
CC="$MINGW/x86_64-w64-mingw32-clang"
if [ ! -x "$CC" ]; then
  echo "mingw clang not found at $CC (set MINGW)" >&2
  exit 1
fi
if [ ! -f "$DOOMGEN_DIR/doomgeneric.c" ]; then
  echo "doomgeneric sources not found at $DOOMGEN_DIR (set DOOMGEN_DIR)" >&2
  exit 1
fi
mkdir -p "$OUT"
cp "$GFX_DIR/doomgeneric_d3d11.c" "$DOOMGEN_DIR/doomgeneric_d3d11.c"
cp "$GFX_DIR/d3d11_tri_shaders.h" "$DOOMGEN_DIR/d3d11_tri_shaders.h"

CORE="am_map d_event d_items d_iwad d_loop d_main d_mode d_net doomdef doomgeneric doomstat \
dstrings dummy f_finale f_wipe g_game gusconf hu_lib hu_stuff i_cdmus i_endoom i_input \
i_joystick i_scale i_sound i_system i_timer i_video icon info m_argv m_bbox m_cheat \
m_config m_controls m_fixed m_menu m_misc m_random memio mus2mid p_ceilng p_doors p_enemy \
p_floor p_inter p_lights p_map p_maputl p_mobj p_plats p_pspr p_saveg p_setup p_sight \
p_spec p_switch p_telept p_tick p_user r_bsp r_data r_draw r_main r_plane r_segs r_sky \
r_things s_sound sha1 sounds st_lib st_stuff statdump tables v_video w_checksum w_file \
w_file_stdc w_main w_wad wi_stuff z_zone doomgeneric_d3d11"

CFLAGS="-O1 -DNORMALUNIX -D_DEFAULT_SOURCE -w"
for f in $CORE; do
  echo "$f"
done | xargs -P 8 -I{} sh -c '"$0" $1 -c "$2/{}.c" -o "$3/{}.o"' "$CC" "$CFLAGS" "$DOOMGEN_DIR" "$OUT"

"$CC" -O1 -o "$OUT/doomgeneric_d3d11.exe" "$OUT"/*.o -ld3d11 -luser32 -lkernel32 -lwinmm -lws2_32 -lm
ls -la "$OUT/doomgeneric_d3d11.exe"
