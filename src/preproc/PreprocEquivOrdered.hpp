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
#pragma once

#include <vector>

#include "PreprocSharpEquiv.hpp"

namespace bipe {

/**
 * @brief Sharp-equivalence preprocessing with a variable-order constraint.
 *
 * Extends PreprocSharpEquiv by enforcing that a gate for variable y is only
 * kept when every input variable x of the gate satisfies order[x] < order[y].
 * Gates that violate this constraint are discarded and their output variable
 * is moved back to the input set, making it non-eliminable.
 *
 * This is needed when the preprocessed formula will be handed to a compiler
 * (e.g. d-DNNF) that requires a fixed variable ordering: every functional
 * definition must be "below" its defining variables in the ordering.
 *
 * If the order vector is empty on construction, natural order is used:
 * order[v] = v (lower-indexed variables are processed first).
 */
class PreprocEquivOrdered : public PreprocSharpEquiv {
 public:
  /**
   * @param nbVar  Total number of variables in the formula.
   * @param order  order[v] gives the position of variable v in the ordering.
   *               If empty, natural order (order[v] = v) is used.
   */
  PreprocEquivOrdered(unsigned nbVar, const std::vector<unsigned>& order);

  void run(Problem& problem, const OptionPreproc& options,
           std::ostream& out) override;

 private:
  std::vector<unsigned> m_order;

  /**
   * @brief Removes gates that violate the variable ordering.
   *
   * A gate g is valid iff order[g.output.var()] > order[l.var()] for every
   * input literal l of g.  Invalid gates are removed from the gate list and
   * their output variable is appended to `input` (it becomes non-eliminable).
   *
   * @param[in,out] gates The set of gates to filter.
   * @param[in,out] input The current input set; invalid gate outputs are added.
   */
  void filterGatesByOrder(std::vector<Gate>& gates,
                          std::vector<Var>& input) const;
};

}  // namespace bipe
