/**
 * reducer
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

#include <iostream>
#include <vector>

#include "src/utils/ProblemTypes.hpp"
#include "src/utils/Timer.hpp"

namespace bipe {
namespace reducer {

/**
 * @brief Distillation via CaDiCaL inprocessing (Arjun `distill-cls` analogue).
 *
 * Hands the formula to a fresh CaDiCaL solver and runs ONLY the inprocessing
 * passes that preserve the set of models -- vivification/distillation
 * (CDCL-strength redundant-literal removal), subsumption, transitive reduction
 * of the binary-implication graph, and failed-literal probing (entailed backbone
 * units).  Every variable-removing or count-changing pass is DISABLED: BVE
 * (`elim`), blocked-clause elimination (`block`), covered-clause elimination
 * (`cover`), SCC / equivalent-literal substitution (`decompose`), gate
 * congruence (`congruence`), variable instantiation (`instantiate`),
 * conditioning (`condition`), factoring (`factor`) and SAT sweeping (`sweep`).
 *
 * Only the INPUT (projected support) variables are FROZEN.  CaDiCaL keeps a
 * frozen variable's derived units in the main clause set, but moves a non-frozen
 * variable's reconstruction onto a separate extension stack (invisible to
 * `traverse_clauses`).  Freezing ALL variables therefore makes the pass inert
 * (it cannot touch any clause); freezing NONE makes `traverse_clauses` return a
 * non-equivalent (count-wrong) formula.  Freezing only the inputs lets vivify/
 * subsume actually shorten the (functionally-defined) output clauses, and any
 * output variable CaDiCaL FIXES (probe) is re-pinned afterwards with its forced
 * polarity from `fixed()` (a genuinely-freed variable is left unpinned).
 *
 * Correctness: each enabled pass only strengthens clauses or removes/derives
 * entailed clauses; the input set is preserved verbatim and every removed output
 * variable is either defined (factor 1) or re-pinned at its forced value, so the
 * (projected) model count is preserved EXACTLY.
 *
 * Motivation: this is the CDCL distillation bipe's BCP-only vivification cannot
 * perform.  It shrinks BOTH the size (shorter and fewer clauses) and the primal
 * graph treewidth (shorter clauses create fewer primal edges).
 */
class CadicalInprocess {
 private:
  std::ostream& m_out;
  long long m_litsRemoved = 0;
  long long m_clausesRemoved = 0;

 public:
  explicit CadicalInprocess(std::ostream& out) : m_out(out) {}

  /**
   * @brief Distill @p clauses in place via CaDiCaL inprocessing.
   *
   * @param nbVar    Number of variables (all are frozen).
   * @param[in,out] clauses  Clause set; replaced by the distilled formula.
   * @param rounds   CaDiCaL `simplify` rounds (more = more thorough/slower).
   * @param verbose  Print before/after statistics.
   * @param timer    Enforces the global time limit (CaDiCaL terminator).
   * @return false iff the formula was proven UNSAT (clauses then hold a single
   *         empty clause); true otherwise.
   */
  bool run(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
           const std::vector<bool>& isInput, int rounds, bool verbose,
           const Timer& timer);

  inline long long litsRemoved() const { return m_litsRemoved; }
  inline long long clausesRemoved() const { return m_clausesRemoved; }
};

}  // namespace reducer
}  // namespace bipe
