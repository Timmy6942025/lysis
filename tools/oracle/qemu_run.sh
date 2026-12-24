#!/bin/bash
# qemu_run.sh — run a static x86-64 Linux ELF inside a minimal qemu-system-x86_64 VM.
#
#   tools/oracle/qemu_run.sh <x86-64-linux-elf> [args ignored]
#
# Boots the Alpine netboot kernel with an initramfs containing /init (our
# wrapper) and /test (the binary). /init prints QEMU_BEGIN, runs /test, prints
# QEMU_EXIT=<code> on the serial console, then powers the VM off. Lines between
# the two markers are the test's stdout and become this script's stdout; the
# exit code becomes this script's exit status.
#
# Env: QEMU_TIMEOUT (default 90s), QEMU_BIN (default ~/.homebrew/bin/qemu-system-x86_64).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
QDIR="$HERE/qemu"
QEMU="${QEMU_BIN:-$HOME/.homebrew/bin/qemu-system-x86_64}"
[ -x "$QEMU" ] || QEMU="$(command -v qemu-system-x86_64 || true)"
BIN="${1:?usage: qemu_run.sh <elf> [args]}" ; shift || true
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
[ -f "$BIN" ] || { echo "qemu_run: no such file: $BIN" >&2; exit 127; }
if [ ! -f "$QDIR/vmlinuz-virt" ] || [ ! -x "$QDIR/init.x86_64" ]; then
  "$HERE/build_qemu_assets.sh" >&2 || exit 1
fi
[ -n "$QEMU" ] || { echo "qemu_run: qemu-system-x86_64 not found (brew install qemu)" >&2; exit 127; }

TMP="$(mktemp -d "${TMPDIR:-/tmp}/lysis-qemu.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT
python3 "$QDIR/mkcpio.py" "$TMP/initramfs.cpio.gz" \
  "init:0100755:$QDIR/init.x86_64" "test:0100755:$BIN" || exit 1

LOG="$TMP/out.log"
timeout "${QEMU_TIMEOUT:-90}" "$QEMU" -nographic -no-reboot -m 256M -cpu max \
  -kernel "$QDIR/vmlinuz-virt" -initrd "$TMP/initramfs.cpio.gz" \
  -append "console=ttyS0 quiet panic=-1 loglevel=0" >"$LOG" 2>"$TMP/err.log" </dev/null
qrc=$?
tr -d '\r' <"$LOG" >"$TMP/clean.log"
if ! grep -q 'QEMU_BEGIN' "$TMP/clean.log" || ! grep -q 'QEMU_EXIT=' "$TMP/clean.log"; then
  echo "qemu_run: missing marker (qemu rc=$qrc)" >&2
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
