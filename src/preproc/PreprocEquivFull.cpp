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

#include "PreprocEquivFull.hpp"

#include "src/bipartition/methods/Backbone.hpp"
#include "src/bipartition/methods/DACircuit.hpp"
#include "src/reducer/Method.hpp"
#include "src/utils/Gate.hpp"
#include "src/utils/ProblemTypes.hpp"
#include "src/utils/Timer.hpp"

namespace bipe {

/**
 * @brief PreprocEquivFull::run implementation.
 */
void PreprocEquivFull::run(Problem& problem, const OptionPreproc& options,
                           std::ostream& out) {
  if (options.verbosity) out << "c [PREPROC] Equiv Full (backbone + equiv)\n";

  Timer timer(options.timeout);
  if (options.timeout != 0) timer.start();

  // Phase 1: backbone extraction.
  bipartition::Backbone backbone;
  std::vector<Gate> gates;
  std::vector<std::vector<bool>> setOfModels;
  backbone.run(problem, gates, setOfModels, options.optionBackone, out, timer);

  for (auto& g : gates)
    problem.getClauses().push_back(
        {Lit::makeLit(g.output.var(), g.output.sign())});

  // Phase 2: equivalence detection (equiv only, no OR/XOR).
  bipartition::DACircuit equiv;
  bipartition::OptionDac optionDac = options.optionDac;
  optionDac.computeOr = false;
  optionDac.computeXor = false;
  equiv.run(problem, gates, setOfModels, optionDac, out, timer);

  // Phase 3: literal substitution using the equivalence map.
  std::vector<Lit> substitution_map(2 * problem.getNbVar() + 2, lit_Undef);
  for (unsigned i = 0; i < substitution_map.size(); ++i)
    substitution_map[i].m_x = i;
  for (const auto& g : gates) {
    if (g.type == TypeGate::EQUIV && !g.input.empty()) {
      substitution_map[g.output.intern()] = g.input[0];
      substitution_map[(~g.output).intern()] = ~g.input[0];
    }
  }
  for (auto& clause : problem.getClauses())
    for (auto& lit : clause) lit = substitution_map[lit.intern()];

  // Re-add equivalences as binary clauses so the formula stays complete.
  for (auto& g : gates) {
    if (g.type == TypeGate::EQUIV) {
      problem.getClauses().push_back({~g.output, g.input[0]});
      problem.getClauses().push_back({g.output, ~g.input[0]});
    }
  }

  // Phase 4: clause reduction.
  reducer::Method* rm =
      reducer::Method::makeMethod(options.optionReducer.reducerName, out);
  rm->run(problem.getNbVar(), problem.getClauses(),
          options.optionReducer.nbIterarion, options.verbosity,
          problem.getClauses(), timer);
  delete rm;
}

}  // namespace bipe
