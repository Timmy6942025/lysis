// ARMv8.0-A baseline codegen for host C shims.
//
// The host compiler's default target on Apple Silicon is apple-m1 (ARMv8.5-A with LSE and
// RCpc), which lowers __atomic_* builtins to CASAL/SWPAL/LDADDAL/LDAPR. Lysis must run on
// ARMv8.0-A hosts, so functions that use host atomics are compiled for the generic ARMv8.0-A
// target with the beyond-v8.0 features disabled: clang then emits LDAR/STLR and
// LDAXR/STLXR loops (the same v8.0 sequences the JIT uses when HWCAP_ATOMICS is absent).
#ifndef LYSIS_ARM64_BASELINE_H
#define LYSIS_ARM64_BASELINE_H

#if defined(__aarch64__)
#define LYSIS_ARM64_BASELINE __attribute__((target("cpu=generic,no-lse,no-rcpc,no-v8.1a,no-v8.2a,no-v8.3a,no-v8.4a,no-v8.5a,no-dotprod,no-fp16fml,no-rdm,no-sha3,no-pauth,no-crc,no-aes,no-sha2,no-flagm,no-altnzcv,no-ccidx,no-predres,no-ras,no-sb,no-ssbs")))
#else
#define LYSIS_ARM64_BASELINE
#endif

#endif
