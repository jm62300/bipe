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
#include <string>
#include <vector>

#include "src/utils/ProblemTypes.hpp"
#include "src/utils/Timer.hpp"

namespace bipe {
namespace reducer {

/**
 * @brief Oracle sparsification: redundant-CLAUSE removal via a SAT oracle.
 *
 * A clause C is redundant in F iff the rest of the formula already entails it,
 * i.e.  F\{C} ∧ ¬C  is UNSAT.  Removing such a C leaves the set of models — and
 * therefore the (projected or total) model count — EXACTLY unchanged, while
 * thinning the primal graph and so lowering the tree width the downstream
 * counter is exponential in.  This is the clause-level analogue of
 * reducer::OracleVivification (which removes redundant literals); CMS/Arjun run
 * the two together as `oracle-vivif-sparsify`, paired with occ-ternary-res.
 *
 * Implementation: the solver is loaded ONCE with every clause guarded by a fresh
 * activation variable a_i — clause (¬a_i ∨ C_i).  Assuming a_i=true enforces
 * C_i; assuming a_i=false satisfies the guard and so deactivates C_i.  To test
 * C_k we assume a_i=true for every still-present clause i≠k, a_k=false, and ¬C_k;
 * UNSAT means F\{C_k} ⊨ C_k, so C_k is dropped (its guard is then pinned false
 * permanently, excluding it from every later test).  The solver itself is never
 * modified, mirroring OracleVivification's never-updated-oracle trick.
 *
 * Heuristic only (never affects correctness); bounded by a per-call conflict
 * budget and the global timer.
 */
class OracleSparsification {
 private:
  std::ostream& m_out;
  std::string m_solverName;
  unsigned m_nbRemoved = 0;

 public:
  explicit OracleSparsification(std::ostream& out,
                                const std::string& solverName = "glucose");

  /**
   * @brief Removes redundant clauses from @p clauses in place (emptied slots).
   *
   * @param nbVar       Number of variables.
   * @param[in,out] clauses  Clause set; redundant clauses are cleared (size 0).
   * @param maxConflict Per-call conflict budget for the oracle (0 = unlimited).
   * @param maxCalls    Cap on the number of clause-entailment SAT calls this
   *                    pass may issue (0 = unlimited).
   * @param verbose     Print statistics.
   * @param timer       Enforces the global time limit.
   */
  void run(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
           int maxConflict, long long maxCalls, bool verbose,
           const Timer& timer);

  inline unsigned getNbRemoved() const { return m_nbRemoved; }
};

}  // namespace reducer
}  // namespace bipe
