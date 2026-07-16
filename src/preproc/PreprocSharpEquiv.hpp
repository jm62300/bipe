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

#include "PreprocBase.hpp"
#include "src/utils/Gate.hpp"
#include "src/utils/ProblemTypes.hpp"
#include "src/utils/Timer.hpp"

namespace bipe {

/**
 * @brief Sharp-equivalence preprocessing: bipartition + bounded variable
 * elimination.
 *
 * Computes a bipartition of the variables into an input set and an output set,
 * then eliminates the output variables via gate-based and resolution-based BVE.
 * The resulting formula has the same model count over the input variables as
 * the original formula — it is NOT logically equivalent.
 *
 * Weight-preservation contract (for weighted model counting):
 *   Variables whose two-polarity weights differ must be placed in
 *   `problem.getProtectedVar()` by the caller before invoking `run`.
 *   Protected variables are never placed in the output set and are therefore
 *   never eliminated.
 */
class PreprocSharpEquiv : public PreprocBase {
 public:
  void run(Problem& problem, const OptionPreproc& options,
           std::ostream& out) override;

 protected:
  /**
   * @brief Runs backbone + DAC + full bipartition to determine the input set.
   *
   * Adds an empty clause to `problem` and returns false if the formula is
   * UNSAT (backbone phase proved unsatisfiability).  On success, `input`
   * contains all variables that must not be eliminated and `gates` contains
   * all discovered structural gates.
   *
   * @param[in,out] problem The original formula (never modified here).
   * @param[in]     options All configuration options.
   * @param[in]     out     Progress-log stream.
   * @param[in]     timer   Shared timer for all sub-phases.
   * @param[out]    input   Variables in the computed input set.
   * @param[out]    gates   Gates discovered during backbone/DAC/bipartition.
   * @return True if SAT, false if UNSAT.
   */
  bool computeBipartition(Problem& problem, const OptionPreproc& options,
                          std::ostream& out, Timer& timer,
                          std::vector<Var>& input, std::vector<Gate>& gates);

  /**
   * @brief Runs the reduce + eliminate loop on the original problem clauses.
   *
   * Eliminates output variables (those not in `input`) using the discovered
   * `gates`.  Unit witness literals for each eliminated variable are appended
   * as unit clauses so that full assignments can be reconstructed.
   *
   * @param[in,out] problem The original formula whose clauses are simplified.
   * @param[in]     options All configuration options.
   * @param[in]     out     Progress-log stream.
   * @param[in]     timer   Shared timer.
   * @param[in,out] input   The protected variable set (not modified here).
   * @param[in,out] gates   Gates used to guide elimination.
   */
  void eliminateAndReduce(Problem& problem, const OptionPreproc& options,
                          std::ostream& out, Timer& timer,
                          std::vector<Var>& input, std::vector<Gate>& gates);
};

}  // namespace bipe
