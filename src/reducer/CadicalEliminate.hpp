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
 * @brief Variable elimination + inprocessing via CaDiCaL (arjun architecture).
 *
 * Freezes the INPUT set and hands the formula to CaDiCaL with bounded variable
 * elimination ON, so CaDiCaL eliminates only the non-frozen (output) variables
 * -- by gate substitution (elimsubst/elimands/elimites/elimxors) or resolution --
 * together with its inprocessing (vivify, subsume, probe, transitive reduction).
 * This is exactly how Arjun produces its residual (freeze the sampling set, then
 * CMS simplify) and reuses Armin's tuned code instead of bipe's hand-rolled BVE
 * + reducers.
 *
 * Count correctness: every non-input variable is functionally defined by the
 * input (the bipartition guarantees it).  Complete resolution / substitution of
 * a defined variable is existential projection, which preserves the projected
 * model count.  Frozen input variables are never eliminated.  Passes that are
 * NOT count-preserving are disabled (block, cover, decompose, congruence,
 * instantiate, condition, factor, sweep).
 *
 * An eliminated output variable disappears from the clauses; left as-is it would
 * be a FREE variable for the downstream counter (a spurious factor 2).  Each is
 * therefore pinned with a unit clause (it has no clauses left, so any polarity
 * gives factor 1) appended to @p eliminated, which the caller materialises -- the
 * same reconstruction-unit trick bipe's own BVE uses.
 */
class CadicalEliminate {
 private:
  std::ostream& m_out;
  long long m_nbElim = 0;

 public:
  explicit CadicalEliminate(std::ostream& out) : m_out(out) {}

  /**
   * @brief Eliminate non-input variables in @p clauses via CaDiCaL.
   *
   * @param nbVar    Number of variables.
   * @param[in,out] clauses  Clause set; replaced by the residual.
   * @param isInput  isInput[v] == true → v is frozen (never eliminated).
   * @param[out] eliminated  One pinning literal appended per eliminated
   *                         non-input variable (caller materialises as a unit).
   * @param rounds   CaDiCaL simplify rounds.
   * @param resolventLenLimit  Resolvent size cap (elimclslim); <=0 keeps the
   *                           CaDiCaL default.
   * @param boundMax  Elimination grow bound (elimboundmax); <0 keeps the default.
   * @param verbose  Print statistics.
   * @param timer    Enforces the global time limit.
   * @return false iff proven UNSAT (clauses then hold a single empty clause).
   */
  bool run(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
           const std::vector<bool>& isInput, std::vector<Lit>& eliminated,
           int rounds, int resolventLenLimit, int boundMax, bool verbose,
           const Timer& timer);

  inline long long nbElim() const { return m_nbElim; }
};

}  // namespace reducer
}  // namespace bipe
