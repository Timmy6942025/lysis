#!/bin/sh
# Build the Windows PE32+ samples under tools/win/out with clang + lld-link (no Windows SDK).
# The import libraries are generated from .def files by lld-link /dll.
set -eu
cd "$(dirname "$0")"
OUT=out
mkdir -p "$OUT"
LLD_LINK="${LLD_LINK:-lld-link}"
CC="${CC:-clang}"
CFLAGS="--target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-stack-protector"

cat > "$OUT/kernel32.def" <<'DEF'
LIBRARY kernel32.dll
EXPORTS
WriteFile
ExitProcess
GetStdHandle
DEF

cat > "$OUT/ucrtbase.def" <<'DEF'
LIBRARY ucrtbase.dll
EXPORTS
printf
malloc
free
exit
DEF

"$LLD_LINK" /dll /noentry /machine:x64 "/def:$OUT/kernel32.def" "/out:$OUT/kernel32.lib"
"$LLD_LINK" /dll /noentry /machine:x64 "/def:$OUT/ucrtbase.def" "/out:$OUT/ucrtbase.lib"

"$CC" $CFLAGS -c min_sample.c -o "$OUT/min_sample.obj"
"$LLD_LINK" /entry:mainCRTStartup /subsystem:console /nodefaultlib /machine:x64 "/out:$OUT/min_sample.exe" "$OUT/min_sample.obj" "$OUT/kernel32.lib"

"$CC" $CFLAGS -c crt_sample.c -o "$OUT/crt_sample.obj"
"$LLD_LINK" /entry:mainCRTStartup /subsystem:console /nodefaultlib /machine:x64 "/out:$OUT/crt_sample.exe" "$OUT/crt_sample.obj" "$OUT/ucrtbase.lib"

ls -la "$OUT/min_sample.exe" "$OUT/crt_sample.exe"
