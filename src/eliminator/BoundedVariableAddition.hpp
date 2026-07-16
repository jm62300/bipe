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

#include <iostream>
#include <vector>

#include "src/utils/Problem.hpp"
#include "src/utils/ProblemTypes.hpp"
#include "src/utils/Timer.hpp"

namespace bipe {
namespace eliminator {

/**
 * @brief Bounded Variable Addition (Heule, Järvisalo & Biere, 2012).
 *
 * Factors a "grid" of clauses { l ∨ D : l ∈ L, D ∈ R } (every literal in L
 * combined with every remainder in R, i.e. |L|·|R| clauses) by introducing a
 * fresh variable f and replacing the grid with { f ∨ D : D ∈ R } ∪ { ¬f ∨ l :
 * l ∈ L } (|R|+|L| clauses).  Profitable when |L|·|R| > |L|+|R|.
 *
 * Correctness: ∃f. (new clauses) ≡ (old grid) because
 *   ⋀_{l,D}(l ∨ D) = ⋀_D (D ∨ ⋀_l l)  and  ∃f.(new) = (⋀_l l) ∨ (⋀_D D),
 * which are equal.  Hence the count is preserved ONLY when f is existentially
 * projected out — so the new variables are deliberately kept OUT of the
 * projected ("c p show") set.  If the formula had no projection (count over all
 * variables), the projected set is first materialised as {1..origNbVar} so the
 * added variables are excluded; that is count-neutral for the original formula.
 *
 * This mirrors Arjun's SBVA pass (its single biggest raw clause-count reducer),
 * implemented self-contained with the least-occurring-literal greedy.
 */
class BoundedVariableAddition {
 private:
  std::ostream& m_out;
  unsigned m_nbAddedVars = 0;
  long long m_clausesRemoved = 0;  // net clauses removed (grid - replacement)

 public:
  explicit BoundedVariableAddition(std::ostream& out);

  /**
   * @brief Runs BVA in-place on the problem's clauses.
   *
   * @param problem     Formula to transform (clauses, nbVar, projected set).
   * @param maxRounds   Maximum successful additions before stopping (-1 = until
   *                    no profitable grid remains).
   * @param maxNewVars  Cap on the number of fresh variables introduced.
   * @param maxSteps    Work budget (matching probes) guarding the cost.
   * @param verbose     Print statistics.
   * @param timer       Enforces the global time limit.
   * @param structured  When true, break ties between equally-reducing matched
   *                    literals with SBVA's structured (3-hop co-occurrence)
   *                    heuristic instead of picking an arbitrary one — favouring
   *                    grid-preserving factorings that lower the tree width
   *                    (Haberlandt, Green & Heule 2023).  When false, behaves as
   *                    plain BVA (first literal of maximal match count).
   */
  void run(Problem& problem, int maxRounds, unsigned maxNewVars,
           long long maxSteps, bool verbose, const Timer& timer,
           bool structured = true);

  inline unsigned getNbAddedVars() const { return m_nbAddedVars; }
  inline long long getClausesRemoved() const { return m_clausesRemoved; }
};

}  // namespace eliminator
}  // namespace bipe
