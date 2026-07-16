#!/usr/bin/env python3
"""
minimize_cnf.py — delta-debugging clause minimizer for CNF files.

Removes whole clauses from a CNF while a given command still triggers
a target string (default: an assertion failure).

Usage:
    python3 minimize_cnf.py <input.cnf> <exe> [exe-args...] \
        [--target <string>] [--out <output.cnf>]

The exe is called as:  <exe> [exe-args...] -i <candidate.cnf>

Examples:
    python3 minimize_cnf.py fail.cnf ./build/bipe --preproc.preproc-method 3
    python3 minimize_cnf.py fail.cnf ./build/bipe --preproc.preproc-method 3 \
        --target "Assertion.*failed" --out fail_small.cnf
"""
import argparse
import os
import subprocess
import sys
import tempfile


def parse_cnf(path):
    comments, clauses, weights = [], [], []
    with open(path) as f:
        for line in f:
            line = line.rstrip("\n")
            if line.startswith("p cnf"):
                pass  # recomputed on write
            elif line.startswith("c p weight"):
                weights.append(line)
            elif line.startswith("c"):
                comments.append(line)
            elif line.strip():
                lits = line.split()
                if lits and lits[-1] == "0":
                    lits = lits[:-1]
                if lits:
                    clauses.append(lits)
    return comments, clauses, weights


def write_cnf(path, comments, clauses, weights):
    max_var = 0
    for cl in clauses:
        for lit in cl:
            v = abs(int(lit))
            if v > max_var:
                max_var = v
    with open(path, "w") as f:
        for c in comments:
            f.write(c + "\n")
        f.write(f"p cnf {max_var} {len(clauses)}\n")
        for cl in clauses:
            f.write(" ".join(cl) + " 0\n")
        for w in weights:
            f.write(w + "\n")


def check(path, exe, exe_args, target):
    import re
    result = subprocess.run(
        [exe] + exe_args + ["-i", path],
        capture_output=True, text=True, timeout=60,
    )
    output = result.stdout + result.stderr
    return bool(re.search(target, output))


def minimize(comments, clauses, weights, exe, exe_args, target):
    print(f"Starting with {len(clauses)} clauses", flush=True)
    changed = True
    iteration = 0
    while changed:
        changed = False
        iteration += 1
        print(f"  Iteration {iteration}: {len(clauses)} clauses", flush=True)
        chunk_size = max(1, len(clauses) // 2)
        while chunk_size >= 1:
            i = 0
            while i < len(clauses):
                candidate = clauses[:i] + clauses[i + chunk_size:]
                if not candidate:
                    i += chunk_size
                    continue
                with tempfile.NamedTemporaryFile(
                    mode="w", suffix=".cnf", delete=False
                ) as tf:
                    tmp = tf.name
                try:
                    write_cnf(tmp, comments, candidate, weights)
                    if check(tmp, exe, exe_args, target):
                        removed = len(clauses) - len(candidate)
                        clauses = candidate
                        changed = True
                        print(
                            f"    Removed {removed} clauses -> {len(clauses)} remain",
                            flush=True,
                        )
                    else:
                        i += chunk_size
                finally:
                    os.unlink(tmp)
            chunk_size //= 2
    print(f"Minimized to {len(clauses)} clauses", flush=True)
    return clauses


def filter_weights(clauses, weights):
    used = set(abs(int(l)) for cl in clauses for l in cl)
    result = []
    for w in weights:
        parts = w.split()
        if len(parts) >= 5:
            try:
                if abs(int(parts[3])) in used:
                    result.append(w)
            except ValueError:
                result.append(w)
        else:
            result.append(w)
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                  formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cnf", help="Input CNF file")
    ap.add_argument("exe", help="Executable to test")
    ap.add_argument("exe_args", nargs="*", help="Extra arguments passed to exe before -i")
    ap.add_argument("--target", default="Assertion.*failed",
                    help="Regex that must match stderr/stdout (default: Assertion.*failed)")
    ap.add_argument("--out", default=None,
                    help="Output path (default: <input>_min.cnf)")
    args = ap.parse_args()

    out = args.out or args.cnf.replace(".cnf", "_min.cnf")
    comments, clauses, weights = parse_cnf(args.cnf)

    clauses = minimize(comments, clauses, weights, args.exe, args.exe_args, args.target)
    weights = filter_weights(clauses, weights)
    write_cnf(out, comments, clauses, weights)

    with tempfile.NamedTemporaryFile(mode="w", suffix=".cnf", delete=False) as tf:
        tmp = tf.name
    write_cnf(tmp, comments, clauses, weights)
    ok = check(tmp, args.exe, args.exe_args, args.target)
    os.unlink(tmp)

    if ok:
        print(f"Verified: target still triggered -> {out}")
    else:
        print(f"WARNING: target no longer triggered! Saved anyway to {out}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
