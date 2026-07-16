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
#include "OracleSparsification.hpp"

#include "src/solver/WrapperSolver.hpp"
#include "src/utils/Problem.hpp"

namespace bipe {
namespace reducer {

/**
 * @brief OracleSparsification::OracleSparsification implementation.
 */
OracleSparsification::OracleSparsification(std::ostream& out,
                                           const std::string& solverName)
    : m_out(out), m_solverName(solverName) {}

/**
 * @brief OracleSparsification::run implementation.
 */
void OracleSparsification::run(unsigned nbVar,
                               std::vector<std::vector<Lit>>& clauses,
                               int maxConflict, long long maxCalls, bool verbose,
                               const Timer& timer) {
  // Guard every (non-empty) clause with a fresh activation variable a_i: the
  // augmented clause is (¬a_i ∨ C_i).  a_i = nbVar + 1 + (slot index).
  std::vector<std::vector<int>> intCls;
  intCls.reserve(clauses.size());
  std::vector<int> actVar(clauses.size(), 0);   // activation var per clause
  std::vector<int> actPos(clauses.size(), -1);  // its slot in `assums`
  std::vector<Lit> assums;                       // a_i = true for each guard

  int nextVar = (int)nbVar;
  for (unsigned i = 0; i < clauses.size(); i++) {
    if (clauses[i].empty()) continue;
    int av = ++nextVar;
    actVar[i] = av;
    intCls.emplace_back();
    auto& row = intCls.back();
    row.reserve(clauses[i].size() + 1);
    for (Lit l : clauses[i]) row.push_back(l.human());
    row.push_back(-av);  // ¬a_i
    actPos[i] = (int)assums.size();
    assums.push_back(Lit::makeLitTrue(av));
  }
  if (intCls.empty()) return;

  Problem p(nextVar, intCls, std::vector<int>(), std::vector<int>());
  WrapperSolver* solver = WrapperSolver::makeWrapperSolver(m_solverName, m_out);
  solver->initSolver(p);
  solver->setTimer(&timer);
  solver->setNeedModel(false);
  solver->setIncrementalMode(true);

  long long nbCalls = 0;
  for (unsigned i = 0; i < clauses.size() && !timer.isTimeout(); i++) {
    // Only test genuine clauses (units are cheap and left to probing).
    if (clauses[i].size() < 2) continue;
    if (maxCalls > 0 && nbCalls >= maxCalls) break;
    nbCalls++;
    const int pos = actPos[i];

    // Deactivate C_i (a_i=false) and assume ¬C_i; every other present clause
    // stays active (a_j=true) — so the solver sees exactly F\{C_i} ∧ ¬C_i.
    assums[pos] = Lit::makeLitFalse(actVar[i]);
    const size_t mark = assums.size();
    for (Lit l : clauses[i]) assums.push_back(~l);

    solver->setAssumption(assums);
    Status st = solver->solveLimited(maxConflict);

    assums.resize(mark);  // drop the ¬C_i literals
    if (st == Status::UNS) {
      // F\{C_i} ⊨ C_i: drop C_i and pin its guard false for all later tests.
      clauses[i].clear();
      assums[pos] = Lit::makeLitFalse(actVar[i]);
      m_nbRemoved++;
    } else {
      // Keep C_i: re-activate its guard.
      assums[pos] = Lit::makeLitTrue(actVar[i]);
    }
  }

  solver->cleanAssumption();
  delete solver;

  // Compact away the emptied slots so downstream passes never see size-0
  // clauses within the same round.
  if (m_nbRemoved) {
    unsigned j = 0;
    for (unsigned i = 0; i < clauses.size(); i++)
      if (!clauses[i].empty()) {
        if (i != j) clauses[j] = std::move(clauses[i]);
        j++;
      }
    clauses.resize(j);
  }

  if (verbose)
    m_out << "c [ORACLE-SPARSIF] #clauses-removed: " << m_nbRemoved << "\n";
}  // run

}  // namespace reducer
}  // namespace bipe
