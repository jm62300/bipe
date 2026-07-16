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

#include "src/utils/ProblemTypes.hpp"
#include "src/utils/Timer.hpp"

namespace bipe {
namespace eliminator {

/**
 * @brief Failed-literal probing (a.k.a. full probing).
 *
 * For each free variable v it probes v and ¬v via unit propagation:
 *   - if assuming v leads to a conflict, ¬v is forced (failed literal);
 *   - a literal implied by BOTH v and ¬v is entailed (a backbone literal).
 * Every literal it fixes is logically entailed by the formula, so recording it
 * as a unit can never change the model count over any projection — the pass is
 * unconditionally count-preserving and needs no projected/protected/gate
 * bookkeeping.  Fixed units then simplify the formula (satisfied clauses
 * dropped, falsified literals removed) via the propagator.
 *
 * Equivalence substitution is intentionally NOT performed here: removing a
 * variable that is determined by a non-projected variable can change the
 * projected count, so it is left out to keep the pass safe by construction.
 */
class Probing {
 private:
  std::ostream& m_out;
  unsigned m_nbFixed = 0;

 public:
  explicit Probing(std::ostream& out);

  /**
   * @brief Runs failed-literal probing to a fixed point, in-place.
   *
   * @param nbVar       Number of variables.
   * @param[in,out] clauses  Clause set; replaced by the simplified formula.
   * @param maxRounds   Maximum probing sweeps over all variables (-1 = until a
   *                    fixed point).
   * @param verbose     Print statistics.
   * @param timer       Enforces the global time limit.
   */
  void run(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
           int maxRounds, bool verbose, const Timer& timer);

  inline unsigned getNbFixed() const { return m_nbFixed; }
};

}  // namespace eliminator
}  // namespace bipe
