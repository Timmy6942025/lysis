#!/bin/bash
# build_qemu_assets.sh — fetch a minimal x86-64 Linux kernel and build the qemu init.
# Assets land in tools/oracle/qemu/ (vmlinuz-virt, init.x86_64). Idempotent.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)/qemu"
mkdir -p "$HERE"
cd "$HERE"

if [ ! -f vmlinuz-virt ]; then
  echo ">> downloading Alpine netboot kernel (vmlinuz-virt)"
  ok=0
  for v in 3.20 3.21 3.19 edge; do
    for base in https://dl-cdn.alpinelinux.org/alpine/v${v}/releases/x86_64/netboot \
                https://dl-cdn.alpinelinux.org/alpine/${v}/releases/x86_64/netboot; do
      if curl -fsSL --connect-timeout 10 -o vmlinuz-virt.tmp "$base/vmlinuz-virt"; then
        mv vmlinuz-virt.tmp vmlinuz-virt; ok=1; echo "   got $base/vmlinuz-virt"; break 2
      fi
    done
  done
  if [ "$ok" = 0 ]; then
    echo "!! could not download kernel; set VMLINUZ=/path/to/bzImage or place tools/oracle/qemu/vmlinuz-virt" >&2
    exit 1
  fi
fi

if [ ! -x init.x86_64 ] || [ init.c -nt init.x86_64 ]; then
  echo ">> building qemu init"
  clang --target=x86_64-linux-gnu -O2 -nostdlib -ffreestanding -fuse-ld=lld -static \
        -Wl,-e,_start -o init.x86_64 init.c
fi
echo "qemu assets ready in $HERE"
ls -lh vmlinuz-virt init.x86_64
