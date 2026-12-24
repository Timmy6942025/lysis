#!/bin/sh
# Gate 3 D3D11/DXVK report: rebuild the samples + patched DXVK shims, then run the
# D3D11 clear sample under lysis and show the tail of the output.
#
# Prereqs: DXVK 2.5.3 x64 DLLs at $DXVK_SRC (default ~/.capy/work/lysis-gfx/dxvk-2.5.3/x64)
#          from https://github.com/doitsujin/dxvk/releases/tag/v2.5.3
# Build:   tools/gfx/build_samples.sh  (copies + patches the DXVK DLLs into tools/gfx/out/)
# Run:     ./lysis run tools/gfx/out/d3d11_clear.exe
set -eu
cd "$(dirname "$0")/../.."
export PATH="$HOME/.homebrew/bin:$PATH"
bash tools/gfx/build_samples.sh
./lysis run tools/gfx/out/d3d11_clear.exe
