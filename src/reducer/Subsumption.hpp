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
 * @brief Global subsumption + self-subsuming resolution.
 *
 * Unlike EliminatorResolution::backwardSubsumeAndStrengthen (which only looks at
 * freshly-produced resolvents), this pass removes every clause subsumed by
 * another clause anywhere in the formula and strengthens clauses by
 * self-subsuming resolution (drop a literal whose negation makes the clause
 * subsumed by another).  Both operations are model-count preserving, so the
 * result has exactly the same projected count.
 *
 * Operates in-place on the clause vector (no Propagator needed); subsumed
 * clauses are emptied and left for the caller's empty-clause trimming.
 */
class Subsumption {
 private:
  std::ostream& m_out;
  unsigned m_nbRemoveClause = 0;
  unsigned m_nbRemoveLit = 0;

 public:
  explicit Subsumption(std::ostream& out);

  /**
   * @brief Runs subsumption + self-subsuming resolution to a fixed point.
   *
   * @param nbVar       Number of variables in the formula.
   * @param[in,out] clauses  Clause set, modified in-place (subsumed clauses are
   *                    emptied; strengthened clauses shrink).
   * @param nbIteration Maximum rounds; -1 = run until a fixed point.
   * @param verbose     Print per-round statistics.
   * @param timer       Enforces the global time limit.
   */
  void run(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
           int nbIteration, bool verbose, const Timer& timer);

  inline unsigned getNbRemoveClause() const { return m_nbRemoveClause; }
  inline unsigned getNbRemoveLit() const { return m_nbRemoveLit; }
};

}  // namespace reducer
}  // namespace bipe
