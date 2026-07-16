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
 * @brief Ternary resolution (CMS `occ-ternary-res` analogue).
 *
 * Resolves pairs of short clauses (length <= 3) sharing a variable and appends
 * the resolvent whenever it has length <= 3.  A resolvent is logically entailed
 * by its two parent clauses, so adding it preserves the set of models — and
 * therefore the (projected or total) model count — EXACTLY.  This pass never
 * removes clauses; the short binary/ternary clauses it exposes let the
 * subsequent BVE keep its resolvents short and remove more variables (Arjun runs
 * `occ-ternary-res` immediately before `occ-bve`).  The later subsumption /
 * reduce passes mop up clauses these resolvents subsume.
 *
 * Heuristic only (never affects correctness).  Bounded by a work budget and by
 * an added-clause cap to keep the pass from bloating the formula.
 */
class TernaryResolution {
 private:
  std::ostream& m_out;
  unsigned m_nbAdded = 0;

 public:
  explicit TernaryResolution(std::ostream& out) : m_out(out) {}

  /**
   * @brief Appends new length<=3 resolvents to @p clauses in place.
   *
   * @param nbVar    Number of variables.
   * @param[in,out] clauses  Clause set; new resolvents are appended.
   * @param maxSteps Work budget (number of resolution attempts); <=0 = unbounded.
   * @param verbose  Print statistics.
   * @param timer    Enforces the global time limit.
   */
  void run(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
           long long maxSteps, bool verbose, const Timer& timer);

  inline unsigned getNbAdded() const { return m_nbAdded; }
};

}  // namespace reducer
}  // namespace bipe
