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

#include <iostream>

#include "OptionPreproc.hpp"
#include "PreprocStats.hpp"
#include "src/utils/Problem.hpp"

namespace bipe {

/**
 * @brief Abstract base class for all preprocessing strategies.
 *
 * Each concrete subclass implements one preprocessing method.
 * Callers interact with a PreprocBase* obtained from PreprocManager.
 *
 * Contract on the `protect` set of the Problem:
 *   Variables in `problem.getProtectedVar()` are NEVER eliminated.
 *   For weighted model counting, the caller must populate this set with
 *   every variable whose two-polarity weights differ (non-uniform weight),
 *   otherwise the weighted count may change after preprocessing.
 */
class PreprocBase {
 public:
  virtual ~PreprocBase() = default;

  /**
   * @brief Run the preprocessing method in-place on the given problem.
   *
   * @param[in,out] problem The CNF formula to simplify.
   * @param[in] options     Configuration for all sub-phases.
   * @param[in] out         Stream for progress logging.
   */
  virtual void run(Problem& problem, const OptionPreproc& options,
                   std::ostream& out) = 0;

  /**
   * @brief Per-run statistics record (see PreprocStats).
   *
   * PreprocManager fills the universal fields around `run`; a method may fill
   * its method-specific fields from inside `run`.  Used to emit the single
   * `c [STATS] ...` line at verbosity >= 3.
   */
  PreprocStats& stats() { return m_stats; }

 protected:
  PreprocStats m_stats;
};

}  // namespace bipe
