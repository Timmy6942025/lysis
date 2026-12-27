#!/usr/bin/env python3
"""Measurement helpers for the lysis Gate-1 benchmark scripts.

Subcommands:
  time    run a command N times, report min/median/max ms and stdout sha256
  rss     run a command once and report peak RSS via wait4 ru_maxrss (bytes)
  frames  compute frame-time p50/p95/p99 and dropped-frame count from a CSV
  pct     native-speed percentage (basis points and decimal) from native/lysis ms
  mbps    throughput MB/s from bytes and nanoseconds

All subcommands print one JSON object on stdout.
"""
import argparse
import hashlib
import json
import os
import statistics
import subprocess
import sys
import time

RUN_DEVNULL = subprocess.DEVNULL


def json_print(obj):
    print(json.dumps(obj, sort_keys=True))


def cmd_time(args):
    cmd = args.cmd
    if cmd and cmd[0] == "--":
        cmd = cmd[1:]
    if not cmd:
        raise SystemExit("time: no command given")

    def capture_once(argv):
        p = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        return p.returncode, p.stdout

    rc, out = capture_once(cmd)
    digest = hashlib.sha256(out).hexdigest()
    samples_ns = []
    exit_ok = rc == 0
    for _ in range(max(1, args.reps)):
        t0 = time.perf_counter_ns()
        p = subprocess.run(cmd, stdout=RUN_DEVNULL, stderr=RUN_DEVNULL)
        dt = time.perf_counter_ns() - t0
        if p.returncode != 0:
            exit_ok = False
        samples_ns.append(dt)
    samples_ms = [ns / 1e6 for ns in samples_ns]
    json_print({
        "cmd": cmd,
        "exit_ok": exit_ok,
        "reps": len(samples_ms),
        "min_ms": round(min(samples_ms), 3),
        "median_ms": round(statistics.median(samples_ms), 3),
        "max_ms": round(max(samples_ms), 3),
        "stdout_sha256": digest,
        "stdout_bytes": len(out),
    })


def cmd_pair(args):
    native = [args.native]
    lysis = [args.lysis, "run", args.elf]

    def capture_once(argv):
        p = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        return p.returncode, p.stdout

    nrc, nout = capture_once(native)
    lrc, lout = capture_once(lysis)
    ndigest = hashlib.sha256(nout).hexdigest()
    ldigest = hashlib.sha256(lout).hexdigest()
    exit_ok = nrc == 0 and lrc == 0
    ns = []
    ls = []
    for i in range(max(1, args.reps)):
        order = (native, lysis) if i % 2 == 0 else (lysis, native)
        for cmd in order:
            t0 = time.perf_counter_ns()
            p = subprocess.run(cmd, stdout=RUN_DEVNULL, stderr=RUN_DEVNULL)
            dt = (time.perf_counter_ns() - t0) / 1e6
            if p.returncode != 0:
                exit_ok = False
            if cmd is native:
                ns.append(dt)
            else:
                ls.append(dt)
    nmin = min(ns)
    lmin = min(ls)
    bp = 0 if lmin <= 0 else int(round(nmin * 10000.0 / lmin))
    json_print({
        "native_cmd": native,
        "lysis_cmd": lysis,
        "exit_ok": exit_ok,
        "reps": len(ns),
        "native_min_ms": round(nmin, 3),
        "native_median_ms": round(statistics.median(ns), 3),
        "native_max_ms": round(max(ns), 3),
        "lysis_min_ms": round(lmin, 3),
        "lysis_median_ms": round(statistics.median(ls), 3),
        "lysis_max_ms": round(max(ls), 3),
        "native_samples_ms": [round(x, 3) for x in ns],
        "lysis_samples_ms": [round(x, 3) for x in ls],
        "native_stdout_sha256": ndigest,
        "lysis_stdout_sha256": ldigest,
        "native_stdout_bytes": len(nout),
        "lysis_stdout_bytes": len(lout),
        "speed_bp": bp,
        "speed_pct": round(bp / 100.0, 2),
    })


def cmd_rss(args):
    cmd = args.cmd
    if cmd and cmd[0] == "--":
        cmd = cmd[1:]
    if not cmd:
        raise SystemExit("rss: no command given")
    t0 = time.perf_counter_ns()
    p = subprocess.Popen(cmd, stdout=RUN_DEVNULL, stderr=RUN_DEVNULL)
    _, status, ru = os.wait4(p.pid, 0)
    dt = time.perf_counter_ns() - t0
    raw = ru.ru_maxrss
    # macOS reports ru_maxrss in bytes; Linux reports KiB.
    maxrss_bytes = raw if sys.platform == "darwin" else raw * 1024
    exit_code = os.waitstatus_to_exitcode(status) if hasattr(os, "waitstatus_to_exitcode") else (status >> 8)
    json_print({
        "cmd": cmd,
        "exit_ok": exit_code == 0,
        "ru_maxrss_raw": raw,
        "ru_maxrss_bytes": maxrss_bytes,
        "ru_maxrss_mib": round(maxrss_bytes / 1048576.0, 3),
        "wall_ms": round(dt / 1e6, 3),
    })


def percentile_sorted(xs, p):
    n = len(xs)
    if n == 0:
        return 0.0
    if p <= 0:
        return xs[0]
    if p >= 100:
        return xs[-1]
    rank = int((p * n + 99) // 100)
    return xs[max(0, rank - 1)]


def cmd_frames(args):
    samples = []
    if args.csv and args.csv != "-":
        with open(args.csv) as f:
            for line in f:
                line = line.strip()
                if not line or line.startswith("#"):
                    continue
                try:
                    samples.append(float(line.split(",")[0]))
                except ValueError:
                    continue
    elif args.synthetic:
        # Deterministic stand-in series for harness plumbing checks only.
        base = 16.667
        for i in range(args.synthetic):
            jitter = ((i * 2654435761) % 1000) / 1000.0
            spike = 40.0 if (i % 97) == 0 else 0.0
            samples.append(base + jitter * 2.0 + spike)
    if not samples:
        json_print({"status": "no_samples", "frames": 0})
        return
    xs = sorted(samples)
    budget = args.budget_ms
    dropped = sum(1 for x in xs if x > budget)
    json_print({
        "status": "ok",
        "frames": len(xs),
        "budget_ms": budget,
        "min_ms": round(xs[0], 3),
        "p50_ms": round(percentile_sorted(xs, 50), 3),
        "p95_ms": round(percentile_sorted(xs, 95), 3),
        "p99_ms": round(percentile_sorted(xs, 99), 3),
        "max_ms": round(xs[-1], 3),
        "dropped": dropped,
        "dropped_pct": round(100.0 * dropped / len(xs), 3),
        "fps_avg": round(1000.0 * len(xs) / sum(xs), 3),
    })


def cmd_pct(args):
    native = args.native_ms
    target = args.lysis_ms
    bp = 0 if target <= 0 else int(round(native * 10000.0 / target))
    json_print({
        "native_ms": native,
        "lysis_ms": target,
        "speed_bp": bp,
        "speed_pct": round(bp / 100.0, 2),
    })


def cmd_mbps(args):
    ns = args.ns
    m = 0 if ns <= 0 else int(args.bytes * 1000 // ns)
    json_print({"bytes": args.bytes, "elapsed_ns": ns, "mb_s": m})


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="sub", required=True)

    t = sub.add_parser("time")
    t.add_argument("--reps", type=int, default=5)
    t.add_argument("cmd", nargs=argparse.REMAINDER)
    t.set_defaults(func=cmd_time)

    pr = sub.add_parser("pair")
    pr.add_argument("--reps", type=int, default=20)
    pr.add_argument("--native", required=True)
    pr.add_argument("--lysis", required=True)
    pr.add_argument("--elf", required=True)
    pr.set_defaults(func=cmd_pair)

    r = sub.add_parser("rss")
    r.add_argument("cmd", nargs=argparse.REMAINDER)
    r.set_defaults(func=cmd_rss)

    f = sub.add_parser("frames")
    f.add_argument("--csv")
    f.add_argument("--synthetic", type=int, default=0)
    f.add_argument("--budget-ms", type=float, default=16.667)
    f.set_defaults(func=cmd_frames)

    p = sub.add_parser("pct")
    p.add_argument("--native-ms", type=float, required=True)
    p.add_argument("--lysis-ms", type=float, required=True)
    p.set_defaults(func=cmd_pct)

    m = sub.add_parser("mbps")
    m.add_argument("--bytes", type=int, required=True)
    m.add_argument("--ns", type=int, required=True)
    m.set_defaults(func=cmd_mbps)

    args = ap.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
