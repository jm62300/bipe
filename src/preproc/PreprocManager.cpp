/**
 * bipe
 *  Copyright (C) 2021  Lagniez Jean-Marie
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU Affero General Public License as published
 *  by the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU Affero General Public License for more details.
 *
 *  You should have received a copy of the GNU Affero General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "PreprocManager.hpp"

#include <algorithm>
#include <chrono>
#include <memory>

#include "PreprocEquivFull.hpp"
#include "PreprocEquivLight.hpp"
#include "PreprocEquivOrdered.hpp"
#include "PreprocNone.hpp"
#include "PreprocSharpEquiv.hpp"
#include "optree/EnumMetadata.hpp"
#include "src/eliminator/Degeneracy.hpp"
#include "src/utils/Problem.hpp"

namespace bipe {

namespace {

/// Sum of clause lengths (total number of literals) of a formula.
long long countLiterals(const std::vector<std::vector<Lit>>& clauses) {
  long long n = 0;
  for (const auto& cl : clauses) n += (long long)cl.size();
  return n;
}

/// Estimate the primal-graph treewidth (degeneracy) of a CNF formula.  Builds
/// the primal graph (an edge between any two variables sharing a clause) and
/// returns its degeneracy via the existing eliminator helper.  Clauses longer
/// than kMaxClauseLen are skipped so a few very long clauses cannot make the
/// O(literals^2) edge build blow up — this is only a cheap estimate, computed
/// solely for the verbosity>=3 STATS line.
unsigned estimatePrimalTreewidth(unsigned nbVar,
                                 const std::vector<std::vector<Lit>>& clauses) {
  constexpr size_t kMaxClauseLen = 4096;
  std::vector<std::vector<Var>> adj(nbVar + 1);
  for (const auto& cl : clauses) {
    if (cl.size() < 2 || cl.size() > kMaxClauseLen) continue;
    for (size_t a = 0; a < cl.size(); a++) {
      Var x = cl[a].var();
      if (x < 0 || (unsigned)x > nbVar) continue;
      for (size_t b = a + 1; b < cl.size(); b++) {
        Var y = cl[b].var();
        if (y < 0 || (unsigned)y > nbVar || x == y) continue;
        adj[x].push_back(y);
        adj[y].push_back(x);
      }
    }
  }
  for (auto& nbrs : adj) {
    std::sort(nbrs.begin(), nbrs.end());
    nbrs.erase(std::unique(nbrs.begin(), nbrs.end()), nbrs.end());
  }
  return eliminator::estimateDegeneracy(adj);
}

}  // namespace

/**
 * @brief PreprocManager::run implementation.
 */
void PreprocManager::run(unsigned& nbVar,
                         std::vector<std::vector<int>>& clauses,
                         std::vector<int>& projected, std::vector<int> protect,
                         const OptionPreproc& optionPreproc,
                         const std::vector<unsigned>& order) {
  // ── Runtime configuration selector (auto-config) ──────────────────────────
  // Done here, at the factory entry point, rather than in the standalone CLI so
  // every library client (e.g. the cluster `counter` binary) gets it.  Pick the
  // eliminator preset from the formula's clause/variable density -- a raw
  // feature, computed before any preprocessing -- and override the relevant
  // options on a local copy (the caller's options stay untouched).  The presets
  // and threshold come from an MC2025-track1 34-config sweep (see
  // OptionPreproc::autoConfig).
  OptionPreproc opts = optionPreproc;
  if (opts.autoConfig.get() && opts.optionPreprocMethod == SHARP_EQUIV) {
    const double density =
        nbVar > 0 ? static_cast<double>(clauses.size()) / nbVar : 0.0;
    opts.optionPreprocMethod.set(SHARP_EQUIV);
    if (density >= opts.autoConfigRatio.get()) {
      // Dense → "kitchen": SBVA off, no fill guard, oracle sparsification on.
      opts.optionEliminator.bva.set(false);
      opts.optionEliminator.limitElimFill.set(false);
      opts.optionEliminator.oracleSparsif.set(true);
      std::cout << "c [AUTO-CONFIG] density=" << density
                << " >= " << opts.autoConfigRatio.get()
                << " -> dense preset (kitchen)\n";
    } else {
      // Sparse → "arjun-like": short-resolvent bounded BVE with the fill guard
      // OFF and oracle sparsification ON.  A cluster A/B (2026-06-28) showed
      // this beats the previous guard-on "cap12grow6" sparse preset (122 vs 120
      // solved) and uniquely cracks former-gap instances 128 and 139: with the
      // resolvent-length cap bounding real treewidth, dropping the (degeneracy-
      // based, unreliable) fill guard lets BVE shrink the formula further while
      // oracle-sparsify thins it -- arjun's "no treewidth guard, stay small"
      // recipe.  Count-preserving.
      // Bounded-BVE aggressiveness for the sparse branch (cap =
      // resolvent-length bound on the residual treewidth; grow = per-variable
      // clause allowance).
      int cap = 12, grow = 6;
      const std::string& preset = opts.autoConfigSparsePreset.get();
      if (preset == "aggressive") {
        cap = 16;
        grow = 8;
      } else if (preset == "conservative") {
        cap = 8;
        grow = 4;
      }  // else "arjunlike" (default): cap12/grow6.
      opts.optionEliminator.limitElimFill.set(false);
      opts.optionEliminator.bveMaxResolventLen.set(cap);
      opts.optionEliminator.resolutionGrow.set(grow);
      opts.optionEliminator.oracleSparsif.set(true);
      std::cout << "c [AUTO-CONFIG] density=" << density << " < "
                << opts.autoConfigRatio.get() << " -> sparse preset (" << preset
                << ": guard off + cap" << cap << " + grow" << grow
                << " + oracle-sparsif)\n";
    }
  }

  Problem problem(nbVar, clauses, projected, protect);

  std::unique_ptr<PreprocBase> method;
  switch (opts.optionPreprocMethod.get()) {
    case NONE:
      method = std::make_unique<PreprocNone>();
      break;
    case EQUIV_LIGHT:
      method = std::make_unique<PreprocEquivLight>();
      break;
    case EQUIV_FULL:
      method = std::make_unique<PreprocEquivFull>();
      break;
    case SHARP_EQUIV:
      method = std::make_unique<PreprocSharpEquiv>();
      break;
    case EQUIV_ORDERED:
      method = std::make_unique<PreprocEquivOrdered>(nbVar, order);
      break;
  }

  // Capture "before" statistics for the verbosity>=3 STATS line.  The extra
  // treewidth estimate is only computed when stats are requested.
  const bool emitStats = opts.verbosity.get() >= 3;
  PreprocStats& st = method->stats();
  if (emitStats) {
    st.method = optree::enum_to_string(opts.optionPreprocMethod.get());
    st.varsIn = (long long)problem.getNbVar();
    st.clausesIn = (long long)problem.getClauses().size();
    st.litsIn = countLiterals(problem.getClauses());
    st.projIn = (long long)problem.getProjectedVar().size();
    st.twIn = (long long)estimatePrimalTreewidth(problem.getNbVar(),
                                                 problem.getClauses());
  }

  const auto t0 = std::chrono::steady_clock::now();
  method->run(problem, opts, std::cout);
  const auto t1 = std::chrono::steady_clock::now();

  if (emitStats) {
    st.varsOut = (long long)problem.getNbVar();
    st.clausesOut = (long long)problem.getClauses().size();
    st.litsOut = countLiterals(problem.getClauses());
    st.projOut = (long long)problem.getProjectedVar().size();
    st.twOut = (long long)estimatePrimalTreewidth(problem.getNbVar(),
                                                  problem.getClauses());
    st.tTotal = std::chrono::duration<double>(t1 - t0).count();
    st.print(std::cout);
  }

  // Propagate the updated variable count and projected set back to the caller.
  // BVA may both grow nbVar and, for a standard (non-projected) instance,
  // extend the projected set with its fresh Tseitin-defined variables so the
  // output stays a plain CNF (projected.size() == nbVar ⇒ no "c p show").
  nbVar = problem.getNbVar();
  projected.assign(problem.getProjectedVar().begin(),
                   problem.getProjectedVar().end());

  clauses.clear();
  clauses.reserve(problem.getClauses().size());
  for (auto& cl : problem.getClauses()) {
    clauses.push_back({});
    clauses.back().reserve(cl.size());
    for (auto& l : cl) clauses.back().push_back(l.human());
  }
}

}  // namespace bipe
