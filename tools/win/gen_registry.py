#!/usr/bin/env python3
"""Generate src/win32/registry.blood from the @export entries in src/win32/exports.blood.

The registry maps a Windows import name (e.g. `WriteFile`) to a Win32 API id, builds the
PE import `Resolver` that binds every import to its trampoline slot, and dispatches an id
to the matching Blood export with MS x64 integer arguments already marshalled into `a`.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "src" / "win32" / "exports.blood"
STUBS = ROOT / "tools" / "win" / "stub_names.txt"
OUT = ROOT / "src" / "win32" / "registry.blood"

PAT = re.compile(
    r'@export\("([^"]+)"\)\s*pub fn (\w+)\(([^)]*)\)(\s*->\s*[^ {]+)?',
    re.S,
)


def scalar_conv(ty, expr):
    if ty == "u64":
        return expr
    if ty in ("u32", "u16", "u8", "i64", "i32"):
        return f"{expr}.to_{ty}()"
    raise SystemExit(f"unsupported scalar type {ty}")


def ret_conv(ty, expr):
    ty = ty.strip()
    if ty == "()":
        return None
    if ty == "u64":
        return expr
    if ty in ("u32", "u16", "u8"):
        return f"{expr}.to_u64()"
    if ty == "i32":
        return f"{expr}.to_i64().to_u64()"
    if ty == "i64":
        return f"{expr}.to_u64()"
    if ty == "f32":
        return f"{expr}.to_bits().to_u64()"
    if ty == "f64":
        return f"{expr}.to_bits()"
    raise SystemExit(f"unsupported return type {ty}")


def parse_params(param_src):
    params = []
    for raw in param_src.split(","):
        p = raw.strip()
        if not p:
            continue
        # forms: "mut st: WinState", "st: WinState", "name: type"
        m = re.match(r"(?:(\w+)\s+)?(\w+)\s*:\s*(.+)$", p)
        if not m:
            raise SystemExit(f"bad param {p!r}")
        mode, name, ty = m.group(1) or "", m.group(2), m.group(3).strip()
        params.append((mode, name, ty))
    return params


def main():
    text = SRC.read_text()
    entries = []
    for m in PAT.finditer(text):
        name, fn, param_src, ret = m.group(1), m.group(2), m.group(3), (m.group(4) or "-> ()")
        ret = ret.strip()
        if ret.startswith("->"):
            ret = ret[2:].strip()
        entries.append((name, fn, parse_params(param_src), ret))

    if not entries:
        raise SystemExit("no @export entries found")
    stubs = []
    if STUBS.exists():
        stubs = [ln.strip() for ln in STUBS.read_text().splitlines() if ln.strip() and not ln.startswith("#")]
    n = len(entries)
    total = n + len(stubs)

    lines = []
    lines.append("/// Win32 export registry. Generated from `src/win32/exports.blood` by")
    lines.append("/// `tools/win/gen_registry.py`; do not edit by hand.")
    lines.append("namespace lysis.win32")
    lines.append("")
    lines.append(f"pub const API_COUNT: u64 = {total}")
    lines.append(f"pub const API_REAL_COUNT: u64 = {n}")
    lines.append("pub const API_STRIDE: u64 = 16")
    lines.append("")
    lines.append(f"const IMPORT_NAMES: [str; {total}] = [")
    for name, _, _, _ in entries:
        imp = name[len("lysis_win_"):] if name.startswith("lysis_win_") else name
        lines.append(f'    "{imp}"')
    for name in stubs:
        lines.append(f'    "{name}"')
    lines.append("]")
    lines.append("")
    lines.append(f"const EXPORT_SYMBOLS: [str; {total}] = [")
    for name, _, _, _ in entries:
        lines.append(f'    "{name}"')
    for name in stubs:
        lines.append(f'    "stub_{name}"')
    lines.append("]")
    lines.append("")
    for idx, name in enumerate(stubs):
        lines.append(f"pub const STUB_{name}: u64 = {idx}")
    lines.append("")
    lines.append("/// Windows import name of API `id` (e.g. `WriteFile`).")
    lines.append("pub fn api_import_name(id: u64) -> str {")
    lines.append('    if id < API_COUNT { IMPORT_NAMES[id] } else { "" }')
    lines.append("}")
    lines.append("")
    lines.append("/// Exported Blood symbol backing API `id` (e.g. `lysis_win_WriteFile`).")
    lines.append("pub fn api_symbol(id: u64) -> str {")
    lines.append('    if id < API_COUNT { EXPORT_SYMBOLS[id] } else { "" }')
    lines.append("}")
    lines.append("")
    lines.append("priv fn ascii_lower(c: u8) -> u8 {")
    lines.append("    if c >= 'A' && c <= 'Z' { c + 32 } else { c }")
    lines.append("}")
    lines.append("")
    lines.append("priv fn import_eq(a: str, b: str) -> bool {")
    lines.append("    if a.len() != b.len() { return false }")
    lines.append("    let i: u64 = 0")
    lines.append("    while i < a.len() {")
    lines.append("        if a.byte(i) != b.byte(i) { return false }")
    lines.append("        i += 1")
    lines.append("    }")
    lines.append("    true")
    lines.append("}")
    lines.append("")
    lines.append("priv fn import_eq_nocase(a: str, b: str) -> bool {")
    lines.append("    if a.len() != b.len() { return false }")
    lines.append("    let i: u64 = 0")
    lines.append("    while i < a.len() {")
    lines.append("        if ascii_lower(a.byte(i)) != ascii_lower(b.byte(i)) { return false }")
    lines.append("        i += 1")
    lines.append("    }")
    lines.append("    true")
    lines.append("}")
    lines.append("")
    lines.append("/// Look up the API id for a Windows import name (exact, then ASCII case-insensitive).")
    lines.append("pub fn api_index_of(name: str) -> Option<u64> {")
    lines.append("    let i: u64 = 0")
    lines.append("    while i < API_COUNT {")
    lines.append("        if import_eq(IMPORT_NAMES[i], name) { return .Some(i) }")
    lines.append("        i += 1")
    lines.append("    }")
    lines.append("    i = 0")
    lines.append("    while i < API_COUNT {")
    lines.append("        if import_eq_nocase(IMPORT_NAMES[i], name) { return .Some(i) }")
    lines.append("        i += 1")
    lines.append("    }")
    lines.append("    .None")
    lines.append("}")
    lines.append("")
    lines.append("/// Address of the trampoline slot for API `id`.")
    lines.append("pub fn api_trampoline(base: u64, id: u64) -> u64 {")
    lines.append("    base + id * API_STRIDE")
    lines.append("}")
    lines.append("")
    lines.append("/// Build the PE import resolver binding every Win32 export name to its trampoline slot.")
    lines.append("pub fn build_resolver(tramp_base: u64) -> lysis.loader.pe.Resolver {")
    lines.append("    let r = lysis.loader.pe.Resolver.new()")
    lines.append("    let i: u64 = 0")
    lines.append("    while i < API_COUNT {")
    lines.append('        r.add("", IMPORT_NAMES[i], 0, api_trampoline(tramp_base, i))')
    lines.append("        i += 1")
    lines.append("    }")
    lines.append("    r.set_fallback(api_trampoline(tramp_base, API_COUNT))")
    lines.append("    r")
    lines.append("}")
    lines.append("")
    lines.append("/// Resolve an import name directly to its trampoline slot (for GetProcAddress).")
    lines.append("pub fn resolve_api_trampoline(tramp_base: u64, name: str) -> Option<u64> {")
    lines.append("    match api_index_of(name) {")
    lines.append("        .Some(id) => .Some(api_trampoline(tramp_base, id))")
    lines.append("        .None => .None")
    lines.append("    }")
    lines.append("}")
    lines.append("")
    lines.append("/// Dispatch API `id` with MS x64 integer arguments `a[0..16]` (already marshalled from")
    lines.append("/// guest RCX/RDX/R8/R9 + stack by the runner) and float arguments `xmm[0..4]`")
    lines.append("/// (XMM0..XMM3 low lanes). Returns the value for guest RAX; float returns are also")
    lines.append("/// written to XMM0 by the runner.")
    lines.append("pub fn api_call(id: u64, mut st: WinState, a: [u64; 16], xmm: [u64; 4]) -> u64 needs { lysis.ffi.HostMem, lysis.ffi.WinMem, lysis.ffi.Libc } {")
    lines.append(f"    if id >= API_REAL_COUNT {{ return stub_call(id - API_REAL_COUNT, mut st, a) }}")
    lines.append("    match id {")
    for idx, (name, fn, params, ret) in enumerate(entries):
        call_args = []
        pos = 0
        for mode, pname, ty in params:
            if ty == "WinState":
                call_args.append("mut st" if mode == "mut" else "st")
                continue
            # MS x64 ABI: argument position i goes in XMMi for floats and GPR[i]
            # (RCX/RDX/R8/R9) for integers, independently of the other kind.
            if ty == "f32":
                call_args.append(f"std.f32.from_bits(xmm[{pos}].to_u32())")
            elif ty == "f64":
                call_args.append(f"std.f64.from_bits(xmm[{pos}])")
            else:
                call_args.append(scalar_conv(ty, f"a[{pos}]"))
            pos += 1
        plain = "api_" + fn[4:] if fn.startswith("exp_") else fn
        call = f"{plain}({', '.join(call_args)})"
        out = ret_conv(ret, call)
        if out is None:
            lines.append(f"        {idx} => {{ {call}; 0 }}")
        else:
            lines.append(f"        {idx} => {out}")
    lines.append("        _ => 0")
    lines.append("    }")
    lines.append("}")
    lines.append("")
    OUT.write_text("\n".join(lines))
    print(f"wrote {OUT.relative_to(ROOT)}: {n} APIs")


if __name__ == "__main__":
    main()
