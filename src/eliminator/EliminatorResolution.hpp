/**
 * eliminator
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

#pragma once

#include <queue>
#include <vector>

#include "OptionEliminator.hpp"
#include "src/utils/ProblemTypes.hpp"
#include "src/utils/Timer.hpp"
namespace bipe {
namespace eliminator {

/**
 * @brief Applies Bounded Variable Elimination (BVE) via resolution.
 *
 * This class attempts to simplify a CNF formula by resolving away specific
 * non-input (internal/output) variables, provided that doing so does not
 * exceed a specified clause limit.
 */
class EliminatorResolution {
 private:
  std::vector<signed char> m_marked;
  std::vector<bool> m_isUnit;
  unsigned m_largerClauses;
  int m_maxResolventLen = 0;  ///< Arjun-style fixed resolvent-length cap (0=off)

  // --- Primal-graph degree guard (heuristic only, opt-in, never affects
  // correctness).  Mirrors the machinery in EliminatorGates: tracks, per
  // variable, the set of distinct co-occurring variables (sorted, deduped);
  // edges are only ever added, so the tracked degree is a monotonic upper bound
  // on the true current degree.  Eliminating a variable by resolution turns its
  // neighbourhood into a clique; the *fill-in* this adds drives treewidth, so
  // this guard rejects eliminating any variable whose fill-in exceeds the
  // effective tolerance.  The tolerance is raised adaptively to
  // max(m_maxFill, m_treewidthFactor * estimated treewidth): aggressive on
  // already-wide formulas, conservative on narrow ones.
  bool m_limitElimFill = false;
  int m_maxFill = 0;
  double m_treewidthFactor = 1.0;
  long long m_effectiveMaxFill = 0;  ///< adaptive fill tolerance enforced
  std::vector<char> m_fillMark;      ///< scratch for eliminationFillIn

  // --- Growth-aware acceptance (heuristic only, opt-in, never affects
  // correctness).  When m_resolutionGrowth is set, the strict per-variable
  // no-growth rule (#resolvents <= #removed clauses, resolvent length cap) is
  // dropped in favour of a *global* budget on the chosen cost metric, exactly
  // like EliminatorGates.  A variable is eliminated only if the net change it
  // introduces keeps the running total within budget.  m_curLits / m_curClauses
  // are conservative (they ignore the clauses later removed by subsumption /
  // strengthening / unit propagation), so the tracked totals are an upper bound.
  bool m_resolutionGrowth = false;
  int m_resolutionGrow = 0;  ///< per-variable extra clauses allowed (CMS `grow`)
  bool m_resolutionNonIncreasing = false;  ///< accept only count- and
                                           ///< length-non-increasing eliminations
  CostMetric m_costMetric = COST_LITERALS;
  long long m_litBudget = 0;    ///< max total literals when COST_LITERALS
  long long m_curLits = 0;      ///< running literal total
  long long m_clauseBudget = 0; ///< max total clauses when COST_CLAUSES
  long long m_curClauses = 0;   ///< running clause total

  std::vector<std::vector<Var>> m_primalNeighbors;

  using HeapEntry = std::pair<int, Var>;
  using BVEHeap = std::priority_queue<HeapEntry, std::vector<HeapEntry>,
                                      std::greater<HeapEntry>>;

  /**
   * @brief Selects and extracts a candidate variable for elimination.
   * Uses a lazy min-heap: stale entries (score != score[v]) are skipped.
   */
  Var selectVarAndPop(BVEHeap& heap, std::vector<int>& score,
                      std::vector<bool>& inQueue,
                      std::vector<std::vector<unsigned>>& occClauses);

  /**
   * @brief Performs all pairwise resolutions to eliminate a given variable.
   */
  bool generateAllResolution(Var v, std::vector<std::vector<Lit>>& clauses,
                             std::vector<std::vector<unsigned>>& occClauses,
                             std::vector<std::vector<Lit>>& result);

  /**
   * @brief Check whether the resolvent represented by (clPos\{l}) ∪ tmp is
   * already subsumed by some existing clause.
   *
   * Precondition: m_marked[m.intern()] == 1 for every m in (clPos\{l}) ∪ tmp.
   */
  bool isForwardSubsumed(const std::vector<Lit>& tmp, unsigned resolventSize,
                         const std::vector<std::vector<Lit>>& clauses,
                         const std::vector<std::vector<unsigned>>& occClauses);

  /**
   * @brief For each newly-added resolvent, delete existing clauses it subsumes
   * and strengthen clauses it almost-subsumes (one opposing literal).
   * Unit clauses produced by strengthening are appended to `units`.
   */
  void backwardSubsumeAndStrengthen(
      const std::vector<unsigned>& newIdxs,
      std::vector<std::vector<Lit>>& clauses,
      std::vector<std::vector<unsigned>>& occClauses,
      std::vector<unsigned>& freePlace, std::vector<Lit>& units);

  /**
   * @brief Propagate a queue of unit literals, cascading if further units
   * arise. Re-queues affected variables into the BVE worklist.
   */
  void propagateUnits(std::vector<Lit>& units,
                      std::vector<std::vector<Lit>>& clauses,
                      std::vector<std::vector<unsigned>>& occClauses,
                      std::vector<unsigned>& freePlace,
                      std::vector<Lit>& eliminated, std::vector<Var>& inProcess,
                      std::vector<bool>& inQueue,
                      const std::vector<bool>& isInput);

  /**
   * @brief Builds the initial primal graph (variable co-occurrence) adjacency
   * lists from the clauses.
   *
   * Only called when m_limitElimFill is enabled.
   */
  void buildPrimalGraph(unsigned nbVar,
                        const std::vector<std::vector<Lit>>& clauses);

  /**
   * @brief Inserts a (deduped) edge between two variables in m_primalNeighbors.
   *
   * @return True if the edge was not already present (i.e. it is new).
   */
  bool insertPrimalEdge(Var u, Var v);

  /**
   * @brief Updates the primal graph adjacency lists with the edges induced by
   * the given (newly created) resolvent clauses.
   *
   * Only called when m_limitElimFill is enabled.
   */
  void updatePrimalGraph(const std::vector<std::vector<Lit>>& resolvents);

  /**
   * @brief Fill guard: eliminating @p v turns its neighbourhood into a clique;
   * accepts only if the fill-in (new edges that creates) is within
   * m_effectiveMaxFill.  Simplicial variables (fill-in 0) always pass.
   * Heuristic only; never affects correctness.
   *
   * @return True if the guard accepts eliminating @p v.
   */
  bool respectsFillGuard(Var v);

  /**
   * @brief Growth-budget acceptance test (only used when m_resolutionGrowth).
   *
   * Computes the net change in the active cost metric (literals or clauses) of
   * eliminating @p v — i.e. the resolvents added minus the clauses currently
   * containing @p v removed — and accepts only if the running total stays within
   * budget.  On acceptance the running total is updated.  Heuristic only; never
   * affects correctness.
   *
   * @return True if eliminating @p v is within budget (and the total is bumped).
   */
  bool acceptByBudget(Var v, const std::vector<std::vector<Lit>>& resolvents,
                      const std::vector<std::vector<Lit>>& clauses,
                      const std::vector<std::vector<unsigned>>& occClauses);

  /**
   * @brief Removes a specific clause index from an occurrence list.
   */
  inline void removeOcc(std::vector<unsigned>& occ, unsigned idx) {
    unsigned pos = 0;
    while (pos < occ.size() && occ[pos] != idx) pos++;
    assert(pos < occ.size());
    occ[pos] = occ.back();
    occ.pop_back();
  }

 public:
  /**
   * @brief Attempts to eliminate non-input variables from the formula.
   *
   * @param nbVar The total number of variables in the input formula.
   * @param[in,out] clauses The CNF formula to be processed and modified
   * in-place.
   * @param input The set of protected input variables that must NOT be
   * eliminated.
   * @param[out] eliminated A list to store the literals/variables that were
   * successfully eliminated.
   * @param verbose If true, prints detailed progress information to the
   * standard output.
   * @param limitNbClauses The maximum allowed number of clauses (or maximum
   * growth limit) permitted during the resolution steps.
   * @param timer The timer used to strictly enforce execution time limits.
   * @param opt The elimination tunables; the min-degree guard reuses
   * limit-primal-degree / max-elim-degree.
   * @param growOverride When >= 0, overrides opt.resolution-grow for this call
   * (used by the staged pre/post-oracle BVE schedule). -1 = use opt.
   */
  void eliminate(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
                 std::vector<Var>& input, std::vector<Lit>& eliminated,
                 bool verbose, unsigned limitNbClauses, const Timer& timer,
                 const OptionEliminator& opt, int growOverride = -1);
};

}  // namespace eliminator
}  // namespace bipe