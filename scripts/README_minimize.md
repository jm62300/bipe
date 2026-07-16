# CNF Instance Minimizer

Two-phase delta-debugging toolkit for reducing a CNF file to the smallest
instance that still triggers a given bug.

## Scripts

| Script | What it does |
|---|---|
| `minimize_cnf.py` | Removes whole clauses (fast, large reductions) |
| `shrink_cnf_lits.py` | Removes individual literals from clauses (slower, finer grain) |

Both scripts call the target executable as:

```
<exe> [exe-args...] -i <candidate.cnf>
```

and check whether the output (stdout + stderr) matches a regex (default:
`Assertion.*failed`).

## Typical workflow

```bash
# 1. Clause-level reduction (run first — it's much faster)
python3 scripts/minimize_cnf.py \
    c++/fail.cnf \
    c++/build/bipe \
    --preproc.preproc-method 3

# Output: c++/fail_min.cnf

# 2. Literal-level shrink on the clause-minimized result
python3 scripts/shrink_cnf_lits.py \
    c++/fail_min.cnf \
    c++/build/bipe \
    --preproc.preproc-method 3

# Output: c++/fail_min_tiny.cnf
```

## Options

Both scripts share the same interface:

| Flag | Default | Description |
|---|---|---|
| `--target <regex>` | `Assertion.*failed` | Regex matched against combined stdout+stderr |
| `--out <path>` | `<input>_min.cnf` / `<input>_tiny.cnf` | Output file path |

## Notes on weight annotations (`c p weight`)

Weight lines are preserved as-is and are **not** renumbered. Variable
renumbering would change which variables carry which weights, potentially
suppressing the bug. Unused weight lines (for variables that no longer appear
in any clause) are stripped automatically.

## Algorithm

**`minimize_cnf.py`** — hierarchical delta-debugging:
1. Try removing the top half of remaining clauses; if the bug survives, keep
   the removal.
2. Halve the chunk size and repeat until chunk size reaches 1.
3. Repeat the whole pass until no further reduction is possible.

**`shrink_cnf_lits.py`** — greedy literal removal:
- For each clause, try dropping each literal one at a time; keep the drop if
  the bug still fires.
- Repeat passes over all clauses until nothing can be removed.
