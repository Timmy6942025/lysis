#!/bin/bash
# oracle_run.sh <dynamically-linked-x86-64-elf> — run a glibc dynamic test binary inside
# the qemu-system-x86_64 VM with the rootfs dynamic linker + libc/libm present.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOTFS="${ROOTFS:-$HOME/.capy/work/lysis-rootfs/ubuntu}"
QDIR="$HERE/../oracle/qemu"
QEMU="${QEMU_BIN:-$HOME/.homebrew/bin/qemu-system-x86_64}"
[ -x "$QEMU" ] || QEMU="$(command -v qemu-system-x86_64 || true)"
BIN="${1:?usage: oracle_run.sh <elf>}" ; shift || true
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
TMP="$(mktemp -d "${TMPDIR:-/tmp}/lysis-dyn-qemu.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT
LIB="$ROOTFS/lib/x86_64-linux-gnu"
python3 "$HERE/mkinitramfs.py" "$TMP/initramfs.cpio.gz" \
  "init:0100755:$QDIR/init.x86_64" "test:0100755:$BIN" \
  "lib64/ld-linux-x86-64.so.2:0100755:$ROOTFS/lib64/ld-linux-x86-64.so.2" \
  "lib/x86_64-linux-gnu/libc.so.6:0100755:$LIB/libc.so.6" \
  "lib/x86_64-linux-gnu/libm.so.6:0100755:$LIB/libm.so.6" || exit 1
LOG="$TMP/out.log"
timeout "${QEMU_TIMEOUT:-90}" "$QEMU" -nographic -no-reboot -m 256M -cpu max \
  -kernel "$QDIR/vmlinuz-virt" -initrd "$TMP/initramfs.cpio.gz" \
  -append "console=ttyS0 quiet panic=-1 loglevel=0" >"$LOG" 2>"$TMP/err.log" </dev/null
qrc=$?
tr -d '\r' <"$LOG" >"$TMP/clean.log"
if ! grep -q 'QEMU_BEGIN' "$TMP/clean.log" || ! grep -q 'QEMU_EXIT=' "$TMP/clean.log"; then
  echo "oracle_run: missing marker (qemu rc=$qrc)" >&2
  tail -20 "$TMP/clean.log" >&2; cat "$TMP/err.log" >&2
  exit 125
fi
awk '
/QEMU_BEGIN/ { sub(/^.*QEMU_BEGIN/, ""); if (length($0)) print; p=1; next }
/QEMU_EXIT=/ { p=0; next }
p { print }
' "$TMP/clean.log"
CODE="$(sed -n 's/.*QEMU_EXIT=\([0-9][0-9]*\).*/\1/p' "$TMP/clean.log" | tail -1)"
exit "$CODE"
