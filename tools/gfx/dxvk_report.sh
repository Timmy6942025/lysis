#!/bin/sh
# Fetch the DXVK x64 release into a scratch dir and report which of its d3d11/dxgi/d3d9
# imports lysis.win32 still lacks.
# Usage: sh tools/gfx/dxvk_report.sh [DIR]   (default ~/.capy/work/lysis-gfx)
set -eu
cd "$(dirname "$0")/../.."
DIR="${1:-$HOME/.capy/work/lysis-gfx}"
VER="${DXVK_VERSION:-2.5.3}"
mkdir -p "$DIR"
if [ ! -d "$DIR/dxvk-$VER/x64" ]; then
  curl -sL -o "$DIR/dxvk.tar.gz" "https://github.com/doitsujin/dxvk/releases/download/v$VER/dxvk-$VER.tar.gz"
  tar xzf "$DIR/dxvk.tar.gz" -C "$DIR"
fi
python3 tools/win/inspect_imports.py "$DIR/dxvk-$VER/x64/d3d11.dll" "$DIR/dxvk-$VER/x64/dxgi.dll" "$DIR/dxvk-$VER/x64/d3d9.dll"
