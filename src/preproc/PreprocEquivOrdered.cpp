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

#include "PreprocEquivOrdered.hpp"

namespace bipe {

/**
 * @brief PreprocEquivOrdered constructor.
 */
PreprocEquivOrdered::PreprocEquivOrdered(unsigned nbVar,
                                         const std::vector<unsigned>& order) {
  if (order.empty()) {
    m_order.resize(nbVar + 1);
    for (unsigned v = 0; v <= nbVar; ++v) m_order[v] = v;
  } else {
    m_order = order;
  }
}

/**
 * @brief PreprocEquivOrdered::filterGatesByOrder implementation.
 */
void PreprocEquivOrdered::filterGatesByOrder(std::vector<Gate>& gates,
                                             std::vector<Var>& input) const {
  std::vector<Gate> validGates;
  validGates.reserve(gates.size());

  for (auto& g : gates) {
    // A gate is order-compatible iff all defining inputs come strictly
    // before the output in the ordering.
    bool compatible = true;
    for (auto& l : g.input) {
      if (m_order[g.output.var()] <= m_order[l.var()]) {
        compatible = false;
        break;
      }
    }

    if (compatible) {
      validGates.push_back(g);
    } else {
      // The output variable can no longer be eliminated: move it to input.
      input.push_back(g.output.var());
    }
  }

  gates = std::move(validGates);
}

/**
 * @brief PreprocEquivOrdered::run implementation.
 */
void PreprocEquivOrdered::run(Problem& problem, const OptionPreproc& options,
                              std::ostream& out) {
  if (options.verbosity)
    out << "c [PREPROC ORDERED] Start (bipartition + order filter + BVE)\n";

  Timer timer(options.timeout);
  if (options.timeout != 0) timer.start();

  std::vector<Var> input;
  std::vector<Gate> gates;

  if (!computeBipartition(problem, options, out, timer, input, gates)) return;

  // Filter out gates whose defining variables come after the output in the
  // ordering, and move those output variables back to the input set.
  const unsigned before = gates.size();
  filterGatesByOrder(gates, input);
  if (options.verbosity)
    out << "c [PREPROC ORDERED] Gates removed by order filter: "
        << (before - gates.size()) << "\n";

  eliminateAndReduce(problem, options, out, timer, input, gates);
}

}  // namespace bipe
