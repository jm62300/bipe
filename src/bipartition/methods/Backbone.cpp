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
#include "src/bipartition/methods/Backbone.hpp"

#include <ctime>
#include <vector>

#include "src/solver/WrapperSolver.hpp"

namespace bipe {
namespace bipartition {

/**
 * @brief Backbone::run implementation.
 */
bool Backbone::run(Problem& p, std::vector<Gate>& gates,
                   std::vector<std::vector<bool>>& setOfModels,
                   OptionBackbone option, std::ostream& out,
                   const Timer& timer) {
  std::clock_t currentTime = clock();

  // Init the SAT solver.
  m_solver = WrapperSolver::makeWrapperSolver(option.solverName, out);
  m_solver->initSolver(p);
  m_solver->setNeedModel(true);
  // Bound every SAT call by the preproc deadline: without this a single
  // unlimited solve (nbConflict default 0 == no conflict limit) started before
  // the deadline runs to completion regardless, blowing the budget.
  m_solver->setTimer(&timer);

  // some statistics.
  unsigned nbSatCalls = 1;
  unsigned nbFoundUnit = 0;
  std::vector<Var> activeVar = p.getProjectedVar();

  if (!m_solver->solve()) {
    // A false here is ambiguous when a deadline is set: it can mean genuine
    // UNSAT or an aborted search. If the timer fired, the search was cut short
    // (satisfiability undetermined): abort the backbone as a no-op rather than
    // wrongly reporting UNSAT. Otherwise it really is UNSAT.
    if (timer.isTimeout()) {
      out << "c [BACKBONE] Timeout during initial solve - skipping backbone\n";
      WrapperSolver* tmp = m_solver;
      m_solver = nullptr;
      delete tmp;
      return true;
    }
    return false;
  }
  m_solver->removeFlippable(activeVar);
  m_solver->setReversePolarity(option.reversePolarity);

  std::vector<bool> marked(p.getNbVar() + 1, false);
  std::vector<bool> markedProtected(p.getNbVar() + 1, false);
  std::vector<bool> markedProjected(p.getNbVar() + 1, false);
  std::vector<bool> model = m_solver->getModel();

  for (auto& v : p.getProjectedVar()) markedProjected[v] = true;
  for (auto& v : p.getProtectedVar()) markedProtected[v] = true;

  static int cpt = 0;

  while (activeVar.size()) {
    Var v = activeVar.back();
    activeVar.pop_back();
    if (marked[v] || m_solver->varIsAssigned(v) || markedProtected[v]) continue;
    if (timer.isTimeout()) break;

    nbSatCalls++;

    // test the negation of the literal in order to verify if it is implied
    Lit l = Lit::makeLit(v, model[v]);
    m_solver->pushAssumption(l);
    Status status = m_solver->solveLimited(option.nbConflict);
    m_solver->removeFlippable(activeVar);
    m_solver->popAssumption();

    // If the deadline fired mid-call the search returned UNKNOWN and the model
    // is stale: stop before trusting the result so no garbage model leaks into
    // setOfModels / the marked[] bookkeeping.
    if (timer.isTimeout()) break;

    bool isUnsat = status == Status::UNS;

    if (!isUnsat) {
      // update the model.
      std::vector<bool>& solver_model = m_solver->getModel();
      for (unsigned j = 0; j < model.size(); j++) {
        if (!marked[j] && (model[j] != solver_model[(Var)j])) cpt++;
        marked[j] = marked[j] || (model[j] != solver_model[(Var)j]);
      }
      setOfModels.push_back(solver_model);
    } else {
      nbFoundUnit++;
      if (!m_solver->varIsAssigned(v)) m_solver->addLevelZero(~l);
    }
  }

  // the list of unit literals.
  std::vector<Lit> backbone;
  m_solver->getUnits(backbone);

  for (auto& l : backbone)
    if (markedProjected[l.var()]) gates.push_back({UNIT, l, {}});

  // some statistics.
  out << "c [BACKBONE] Time to compute the backbone: "
      << ((float)(clock() - currentTime) / CLOCKS_PER_SEC) << "\n";
  out << "c [BACKBONE] Number of SAT calls: " << nbSatCalls << "\n";
  out << "c [BACKBONE] Backbone size: " << backbone.size() << "\n";
  out << "c [BACKBONE] Number of units detected by calling the solver: "
      << nbFoundUnit << "\n";

  WrapperSolver* tmp = m_solver;
  m_solver = nullptr;
  delete tmp;
  return true;
}  // run
}  // namespace bipartition
}  // namespace bipe
