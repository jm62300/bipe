#!/usr/bin/env python3
"""
shrink_cnf_lits.py — literal-level shrinker for CNF files.

After clause-level minimization (minimize_cnf.py), this script tries to
remove individual literals from each clause while the target is still triggered.

Weight annotations are preserved as-is (no variable renumbering, because
weights are tied to specific variable numbers).

Usage:
    python3 shrink_cnf_lits.py <input.cnf> <exe> [exe-args...] \
        [--target <string>] [--out <output.cnf>]

Run minimize_cnf.py first, then pass its output here.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile


def parse_cnf(path):
    comments, clauses, weights = [], [], []
    with open(path) as f:
        for line in f:
            line = line.rstrip("\n")
            if line.startswith("p cnf"):
                pass
            elif line.startswith("c p weight"):
                weights.append(line)
            elif line.startswith("c"):
                comments.append(line)
            elif line.strip():
                lits = line.split()
                if lits and lits[-1] == "0":
                    lits = lits[:-1]
                if lits:
                    clauses.append([int(x) for x in lits])
    return comments, clauses, weights


def write_cnf(path, comments, clauses, weights):
    max_var = max((abs(l) for cl in clauses for l in cl), default=0)
    with open(path, "w") as f:
        for c in comments:
            f.write(c + "\n")
        f.write(f"p cnf {max_var} {len(clauses)}\n")
        for cl in clauses:
            f.write(" ".join(str(l) for l in cl) + " 0\n")
        for w in weights:
            f.write(w + "\n")


def check(path, exe, exe_args, target):
    result = subprocess.run(
        [exe] + exe_args + ["-i", path],
        capture_output=True, text=True, timeout=60,
    )
    output = result.stdout + result.stderr
    return bool(re.search(target, output))


def test_clauses(clauses, comments, weights, exe, exe_args, target):
    with tempfile.NamedTemporaryFile(mode="w", suffix=".cnf", delete=False) as tf:
        tmp = tf.name
    try:
        write_cnf(tmp, comments, clauses, weights)
        return check(tmp, exe, exe_args, target)
    finally:
        os.unlink(tmp)


def shrink_lits(comments, clauses, weights, exe, exe_args, target):
    total = sum(len(c) for c in clauses)
    print(f"Starting: {total} lits in {len(clauses)} clauses", flush=True)
    changed = True
    while changed:
        changed = False
        for i in range(len(clauses)):
            cl = clauses[i]
            if len(cl) <= 1:
                continue
            for j in range(len(cl)):
                candidate_cl = cl[:j] + cl[j + 1:]
                candidate = clauses[:i] + [candidate_cl] + clauses[i + 1:]
                if test_clauses(candidate, comments, weights, exe, exe_args, target):
                    clauses = candidate
                    cl = candidate_cl
                    changed = True
                    break
    total = sum(len(c) for c in clauses)
    print(f"After shrink: {total} lits in {len(clauses)} clauses", flush=True)
    return clauses


def filter_weights(clauses, weights):
    used = set(abs(l) for cl in clauses for l in cl)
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
    ap.add_argument("cnf", help="Input CNF file (ideally already clause-minimized)")
    ap.add_argument("exe", help="Executable to test")
    ap.add_argument("exe_args", nargs="*", help="Extra arguments passed to exe before -i")
    ap.add_argument("--target", default="Assertion.*failed",
                    help="Regex that must match stderr/stdout (default: Assertion.*failed)")
    ap.add_argument("--out", default=None,
                    help="Output path (default: <input>_tiny.cnf)")
    args = ap.parse_args()

    out = args.out or args.cnf.replace(".cnf", "_tiny.cnf")
    comments, clauses, weights = parse_cnf(args.cnf)

    clauses = shrink_lits(comments, clauses, weights, args.exe, args.exe_args, args.target)
    weights = filter_weights(clauses, weights)
    write_cnf(out, comments, clauses, weights)

    if test_clauses(clauses, comments, weights, args.exe, args.exe_args, args.target):
        print(f"Verified: target still triggered -> {out}")
        return 0
    else:
        print(f"WARNING: target no longer triggered! Saved anyway to {out}")
        return 1


if __name__ == "__main__":
    sys.exit(main())
