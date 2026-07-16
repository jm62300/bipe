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

#include "PreprocEquivLight.hpp"

#include "src/reducer/Method.hpp"
#include "src/utils/Timer.hpp"

namespace bipe {

/**
 * @brief PreprocEquivLight::run implementation.
 */
void PreprocEquivLight::run(Problem& problem, const OptionPreproc& options,
                            std::ostream& out) {
  if (options.verbosity) out << "c [PREPROC] Equiv Light\n";

  Timer timer(options.timeout);
  if (options.timeout != 0) timer.start();

  reducer::Method* rm =
      reducer::Method::makeMethod(options.optionReducer.reducerName, out);
  rm->run(problem.getNbVar(), problem.getClauses(),
          options.optionReducer.nbIterarion, options.verbosity,
          problem.getClauses(), timer);
  delete rm;
}

}  // namespace bipe
