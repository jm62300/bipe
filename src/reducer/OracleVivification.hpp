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
 * @brief Oracle vivification: redundant-literal removal via a SAT oracle.
 *
 * For a clause C and a literal l ∈ C, l is redundant in C w.r.t. the formula F
 * iff  F ∧ l ∧ ⋀_{m∈C\{l}} ¬m  is UNSAT (no model satisfies C only through l).
 * Such an l can be dropped without changing the set of models — and therefore
 * the (projected or total) model count is preserved exactly.
 *
 * Unlike the BCP-only reducer::Vivification, the entailment check uses a full,
 * conflict-limited SAT search (the "oracle"), so it catches far more redundant
 * literals — this is the self-contained analogue of Arjun/CMS oracle-vivif.
 *
 * Key efficiency/correctness point: every removal preserves logical
 * equivalence, so all intermediate formulas are equivalent to the ORIGINAL one.
 * Hence the solver is loaded ONCE with the original clauses and never updated;
 * its UNSAT verdicts stay valid throughout.  Clauses are never emptied (a clause
 * of size 1 is left as a unit), so no spurious contradiction is introduced.
 */
class OracleVivification {
 private:
  std::ostream& m_out;
  std::string m_solverName;
  unsigned m_nbRemovedLit = 0;
  unsigned m_nbUnits = 0;
  unsigned m_nbCacheHits = 0;  ///< queries answered from the model cache
  double m_spentSec = 0.0;  ///< cumulative time across run() calls (one preproc)
  bool m_giveUp = false;    ///< set after a pass removes nothing; skip the rest

 public:
  explicit OracleVivification(std::ostream& out,
                              const std::string& solverName = "glucose");

  /**
   * @brief Removes redundant literals from @p clauses in place.
   *
   * @param nbVar       Number of variables.
   * @param[in,out] clauses  Clause set, shortened in place.
   * @param maxConflict Per-call conflict budget for the oracle (0 = unlimited).
   * @param verbose     Print statistics.
   * @param timer       Enforces the global time limit.
   */
  void run(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
           int maxConflict, double maxTimeSec, bool useCache, bool giveUp,
           bool verbose, const Timer& timer);

  inline unsigned getNbRemovedLit() const { return m_nbRemovedLit; }
};

}  // namespace reducer
}  // namespace bipe
