# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What is bipe

**bipe** is a C++20 SAT preprocessing library. Its main technique computes a bipartition of a CNF formula's variables into an *input* set (I) and an *output* set (O), where variables in O are functionally defined by I (a Padoa-style definability test), then eliminates O variables via Bounded Variable Elimination (BVE) without changing the model count over the projected variables. It also exposes backbone computation, DAC (Directed Acyclic Circuit) extraction, and several independent CNF-preprocessing pipelines (from plain equivalence reasoning up to a full bipartition+BVE pipeline), most of which can offload work to CaDiCaL's inprocessing instead of bipe's hand-rolled reducers.

## Build commands

The project has two build targets: a static library and a CLI executable.

**Build the library** (`build/libbipe.a`):
```bash
./build.sh          # Release build
./build.sh -d       # Debug build
./build.sh -j       # Parallel build
```

**Build the CLI executable** (`c++/build/bipe`):
```bash
cd c++ && ./build.sh        # builds the library first, then the app
cd c++ && ./build.sh -d     # debug
cd c++ && ./build.sh -j     # parallel
cd c++ && ./build.sh -s     # static executable
```

**Clean:**
```bash
./clean.sh          # clean root library build
cd c++ && ./clean.sh
```

The build fetches the `optree` dependency from GitHub via CMake `FetchContent`. A plain `./build.sh` works out of the box.

**Run:**
```bash
./c++/build/bipe -i instanceTest/cnf2.cnf                  # -i is an alias for --input
./c++/build/bipe -i instanceTest/cnf2.cnf --print-cnf       # print the simplified CNF to stdout
```
There is no `-m`/`--method` selector anymore (an older CLI shape used one) — the CLI always runs `PreprocManager::run`, and which sub-algorithm executes is controlled by `--preproc.preproc-method` (or by `--preproc.auto-config`, on by default). Options are addressed by their full dotted path (e.g. `--preproc.eliminator.bva=0`); `registry.displayHelp` (triggered by `-h`) prints the live tree with current values, which is more trustworthy than any hardcoded example in docs since options change frequently.

## Testing, fuzzing, and bug minimization

There is no automated unit-test suite. Correctness is validated empirically via `scripts/` (run them **from inside `scripts/`** — they use relative paths). The directory ships prebuilt `d4` (model counter) and `minisat` binaries; `make` there builds `cnfuzz` (the DIMACS fuzzer; its minisat sub-target fails because `minisatSolver/` is absent — harmless, the prebuilt binary is used).

**Count-equivalence check** (the ground truth for any preprocessing change — d4 counts the instance before and after bipe):
```bash
cd scripts
./runFeatureTests.sh "<extra bipe options>"     # PASS/FAIL over all instanceTest/cnf*.cnf
./testFeature.sh bench.cnf "<extra bipe options>"  # single instance; exit 1 = count changed
# example: ./runFeatureTests.sh "--preproc.eliminator.cadical-distill 1"
```

**Fuzzing** (find a count-changing/crashing input): generate SAT instances with `./cnfuzz [seed]`, filter with `./minisat` (exit 10 = SAT), feed them to `testFeature.sh`. `searchBadExitQuick.sh <test-script>` automates this loop (it saves failing instances to `/tmp/Ntest.cnf`).

**Minimizing a failing instance** (delta debugging; see `scripts/README_minimize.md`):
```bash
python3 scripts/minimize_cnf.py fail.cnf c++/build/bipe <bipe-args>   # clause-level, run first
python3 scripts/shrink_cnf_lits.py fail_min.cnf c++/build/bipe <bipe-args>  # literal-level
# both match stdout+stderr against --target <regex> (default: Assertion.*failed)
```

`checker.py <cnf> <solution>` verifies a bipartition output with pysat. Beware: some older scripts reference stale paths/options (`testBiPartitionWithChecker.sh` calls `../demo/build/bipe -m B`, `testBE.sh` uses a removed `limit-primal-degree` option) — check a script's command line against the current CLI before trusting a FAIL.

## Architecture

### Two-layer structure

| Layer | Location | Role |
|---|---|---|
| Library | `src/` + root `CMakeLists.txt` | `libbipe.a` — algorithm implementations |
| Application | `c++/` | Standalone CLI that links against the library |

`c++/src/` contains only: `Main.cpp` (entry point — parses args, parses the DIMACS input, then always calls `bipe::PreprocManager::run`), `ParserDimacs.cpp/.hpp` + `BufferRead.hpp` (DIMACS reader), and `Options.hpp` (top-level CLI options: `--input`, `--print-cnf`, plus the whole `bipe::OptionPreproc` tree).

### Library source tree (`src/`)

- **`utils/`** — foundational types used everywhere
  - `ProblemTypes.hpp/.cpp` — `Var` (int), `Lit` (packed int: upper bits = var, LSB = sign), `Clause`
  - `Problem.hpp/.cpp` — CNF formula: clauses + projected/protected variable sets + a heap-variable ordering hint
  - `Gate.hpp` — gate structure shared by DAC and the eliminator
  - `Propagator.hpp/.cpp` — BCP engine reused by the reducers
  - `SymGenerate.hpp/.cpp` — drives the external Shatter symmetry tool (`--B-use-sym`)
  - `Timer.hpp` — wall-clock timer for enforcing time limits (also usable as a solver-side interrupt via `WrapperSolver::setTimer`)
  - `FactoryException.hpp` — thrown by the `*::make*` factories on an unknown name
  - `Options.hpp` — `BipeOptions`, the library-wide option group (backbone/DAC/bipartition sub-options, symmetry toggles); **not** what the CLI registers — the CLI instead builds its tree from `OptionPreproc` (see below)

- **`solver/`** — SAT solver abstraction
  - `WrapperSolver` — abstract base: `initSolver`, `solveLimited`, `setAssumption`, `getModel`, `getCore`, `setTimer`, etc.
  - `WrapperGlucose` / `WrapperCadical` — concrete implementations
  - Instantiated via `WrapperSolver::makeWrapperSolver("glucose"|"cadical", out)`

- **`bipartition/`** — core definability algorithm
  - `methods/Method` — abstract base; `Backbone`, `DACircuit`, `Bipartition` extend it
  - `Bipartition::run(...)` (and `simplifyBackbone` / `simplifyDac`) — builds a Padoa-style dual formula, iterates SAT calls guided by a heuristic, exploits models and symmetries
  - `heuristic/` — variable ordering: `OCC_ASC` (default), `RANDOM`, `NATURAL_ORDER`, `GEN_TAUTS`
  - `option/` — `OptionBipartition`, `OptionBackbone`, `OptionDac` (all optree)

- **`eliminator/`** — Bounded Variable Elimination and its supporting passes, tuned toward preserving low primal-graph treewidth for downstream tree-decomposition model counters (d4/SharpSAT-TD)
  - `Eliminator` — orchestrates `EliminatorGates` (gate-based, via the DAC) and `EliminatorResolution` (resolution-based), alternating passes under a growth/fill budget; never eliminates protected input variables
  - `BoundedVariableAddition` — SBVA-style pass introducing fresh projected variables to factor clause grids (`--bva`, with a structured tie-break `--bva-structured`)
  - `Probing` — failed-literal probing for backbone units
  - `Degeneracy.hpp` — primal-graph degeneracy/treewidth estimator used both by the fill-in elimination guard and by `PreprocManager`'s `--auto-config` density check
  - `OptionEliminator` — the largest option group in the codebase; besides the classic growth budget it exposes an "oracle" family (`oracle-vivif`, `oracle-sparsif`: SAT-proven redundant literal/clause removal, budgeted by conflicts/time/call-count) and a CaDiCaL-offload family (`cadical-distill`, `cadical-reduce`, `cadical-elim`) that can replace bipe's hand-rolled reduce loop or even the whole elimination loop with CaDiCaL inprocessing while keeping the input set frozen — read the option comments in `OptionEliminator.hpp` before touching elimination behavior, they document the Arjun/CMS techniques each option mirrors and why the defaults are what they are

- **`preproc/`** — top-level preprocessing strategy selection (this is what `PreprocManager::run` dispatches on via `PreprocMethod`)
  - `NONE` / `EQUIV_LIGHT` (`PreprocEquivLight`) / `EQUIV_FULL` (`PreprocEquivFull`) — logic-preserving equivalence-based simplification, no bipartition
  - `SHARP_EQUIV` (`PreprocSharpEquiv`, the default) — full bipartition + BVE pipeline; preserves the model count over projected variables but **not** logical equivalence. Before the bipartition it runs `EquivSubstitution` (`--preproc.equiv-subst`, on by default): Arjun-style SCC detection of binary equivalences, substituted in the clauses to fixpoint — collapsing equivalences up front shrinks the independent support (~40% on the mc2025 gate-heavy family) versus leaving them as DACircuit EQUIV gates. Each substituted variable is re-pinned with a unit clause, so nbVar, variable ids and the projected set are untouched (output stays a plain full-projection CNF — keeps d4 out of projected mode, weighted-safe), and protected variables are never substituted away.
  - `EQUIV_ORDERED` (`PreprocEquivOrdered`) — like `SHARP_EQUIV` but only accepts a gate for y when all its defining variables precede y in a caller-supplied order; needed when the output must respect a fixed variable order (e.g. for d-DNNF compilation)
  - `PreprocManager::run` also implements `--preproc.auto-config` (on by default): it picks an eliminator preset from clause/variable density (a "kitchen" preset for dense formulas, an "arjun-like" bounded-BVE preset for sparse ones — see the inline comment and `OptionPreproc.hpp` for the sweep this was tuned against) and forces `SHARP_EQUIV`. This runs inside the library so every caller gets it, not just the CLI.
  - For weighted model counting: any variable whose two polarities carry different weights must be passed in `protect` to `PreprocManager::run`, or `SHARP_EQUIV`/`EQUIV_ORDERED` may eliminate it.

- **`reducer/`** — clause-level simplification building blocks, used both standalone (`EQUIV_LIGHT`/`EQUIV_FULL`) and inside the eliminator's reduce loop
  - `Vivification`, `OccElimination`, `Combinaison` (the default `reducer-name`), `Subsumption`, `TernaryResolution`, `OracleVivification`, `OracleSparsification` (the SAT-oracle passes surfaced by `OptionEliminator`)
  - `CadicalInprocess` / `CadicalEliminate` — thin wrappers driving CaDiCaL's own simplifier for the `cadical-distill`/`cadical-reduce`/`cadical-elim` options

### Option system

All configuration uses **optree** (header-only, fetched at build time from GitHub). Options are declared as `optree::Option<T>` fields inside `optree::OptionGroup` subclasses, nested to form a tree; the CLI addresses any option by its full dotted path (`--preproc.eliminator.oracle-sparsif=1`) and `-h` prints the live tree. The CLI's top-level group is `c++/src/Options.hpp`, which owns a `bipe::OptionPreproc` (`src/preproc/OptionPreproc.hpp`) — itself composed of `OptionReducer`, `eliminator::OptionEliminator`, and the bipartition/backbone/DAC option groups. The older `bipe::BipeOptions` (`src/utils/Options.hpp`) is a separate, smaller library-level group not wired into the CLI.

### Third-party code

- `3rdParty/glucose-3.0/` — Glucose SAT solver (vendored, built as CMake subdir)
- `3rdParty/cadical/` — CaDiCaL SAT solver (vendored, built as CMake subdir); used both as a `WrapperSolver` backend and directly (via `CadicalInprocess`/`CadicalEliminate`) as an alternative inprocessing/elimination engine
- `3rdParty/Shatter/` — symmetry computation tool (precompiled binaries + scripts), driven by `SymGenerate`

### Key data flow

```
DIMACS file
  - ParserDimacs (c++/src)
  - PreprocManager::run (src/preproc)
      applies --auto-config, then dispatches on PreprocMethod:
      NONE / EQUIV_LIGHT / EQUIV_FULL / SHARP_EQUIV / EQUIV_ORDERED
      (SHARP_EQUIV / EQUIV_ORDERED path:)
      EquivSubstitution (src/preproc, SHARP_EQUIV only, --preproc.equiv-subst)
        → Backbone / DACircuit (src/bipartition/methods)
        → Bipartition::run (src/bipartition/methods)
            uses WrapperSolver (src/solver) + HeuristicBipartition (src/bipartition/heuristic)
        → Eliminator::eliminate (src/eliminator)
            gate-based + resolution-based BVE, optionally offloaded to CaDiCaL
  - simplified CNF printed to stdout
```

### Literal encoding

`Lit` packs variable and sign into one `int m_x`: `var = m_x >> 1`, `sign = m_x & 1`. Use `Lit::makeLitTrue(v)`, `Lit::makeLitFalse(v)`, or `~lit` to construct/negate. Human DIMACS integers map via `lit.human()`.
