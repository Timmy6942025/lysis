#!/bin/bash
# fetch_rootfs.sh — download and extract the Ubuntu 24.04 x86-64 base rootfs + libc6-dev
# (glibc headers, crt objects, libc.so.6, libm.so.6) into ~/.capy/work/lysis-rootfs/ubuntu.
# Not committed: ~80 MiB extracted. The built test binaries and expected outputs are.
set -euo pipefail
ROOTFS="${ROOTFS:-$HOME/.capy/work/lysis-rootfs/ubuntu}"
if [ ! -f "$ROOTFS/lib/x86_64-linux-gnu/libc.so.6" ] || [ ! -f "$ROOTFS/usr/include/stdio.h" ]; then
  TMP="$(mktemp -d)"
  curl -fSL -o "$TMP/ubuntu-base.tar.gz" https://cdimage.ubuntu.com/ubuntu-base/releases/24.04/release/ubuntu-base-24.04.5-base-amd64.tar.gz
  mkdir -p "$ROOTFS"
  tar -xzf "$TMP/ubuntu-base.tar.gz" -C "$ROOTFS"
  curl -fSL -o "$TMP/libc6-dev.deb" "https://launchpad.net/ubuntu/+archive/primary/+files/libc6-dev_2.39-0ubuntu8.8_amd64.deb"
  (cd "$TMP" && ar x libc6-dev.deb && tar -xf data.tar.* -C "$ROOTFS")
  rm -rf "$TMP"
fi
echo "rootfs ready: $ROOTFS"
