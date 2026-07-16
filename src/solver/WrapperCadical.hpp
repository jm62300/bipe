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

#include "3rdParty/cadical/src/cadical.hpp"
#include "core/SolverTypes.h"
#include "src/solver/WrapperSolver.hpp"
#include "src/utils/Problem.hpp"
#include "src/utils/ProblemTypes.hpp"
#include "src/utils/Timer.hpp"

namespace bipe {

/**
 * @brief CaDiCaL terminator callback bound to a bipe Timer.
 *
 * CaDiCaL polls terminate() during search, so a solve already in flight is
 * aborted as soon as the bound deadline is reached (returning UNKNOWN).
 */
class TimerTerminator : public CaDiCaL::Terminator {
 public:
  const Timer* m_timer = nullptr;
  bool terminate() override { return m_timer && m_timer->isTimeout(); }
};

/**
 * @brief Concrete implementation of WrapperSolver using the Glucose SAT solver.
 *
 * This class wraps the Glucose solver engine (specifically utilizing
 * `Glucose::Solver`), adapting its internal data structures and methods to
 * satisfy the generic `WrapperSolver` interface used throughout the bipe
 * application.
 */
class WrapperCadical : public WrapperSolver {
 private:
  CaDiCaL::Solver s;
  unsigned m_nbVariable;
  std::vector<std::vector<Lit>> m_clauses;

  std::vector<Lit> m_assumption;
  std::vector<bool> m_model;
  bool m_activeModel;
  bool m_needModel;
  bool m_reversePolarity = false;
  std::vector<Lit> m_core;
  // How many learned clauses (× formula size) may accumulate before rebuilding
  // the solver from scratch.  1 (the historical value) rebuilds as soon as the
  // learnt set reaches the formula size — extremely frequent on solve-heavy
  // phases (the Padoa bipartition triggered ~2000 rebuilds on hard instances,
  // each discarding all learning).  A larger factor keeps the learning and is
  // far faster; set via setRebuildFactor.
  unsigned m_cadicalRedundantLimitFactor = 20;
  TimerTerminator m_terminator;

  /**
   * @brief Remove all the clauses of the solver and rebuild it.
   */
  void reinitCadical();

 public:
  void setRebuildFactor(unsigned factor) override {
    if (factor >= 1) m_cadicalRedundantLimitFactor = factor;
  }

 protected:
  using WrapperSolver::m_isInAssumption;

  inline void manageModel() {
    if (m_needModel || m_reversePolarity) {
      if (m_needModel) {
        m_model.clear();
        m_model.push_back(0);
      }
      for (unsigned i = 1; i <= m_nbVariable; i++) {
        if (m_needModel) m_model.push_back(s.val(i) > 0);
        if (m_reversePolarity) s.phase(-s.val(i));
      }
    }
  }  // manageModel

 public:
  /**
   * @brief Destroys the WrapperCadical object and cleans up the Cadical
   * engine.
   */
  ~WrapperCadical() = default;

  /**
   * @brief Initializes the Cadical solver with the clauses from the given
   * problem.
   * @param p The problem containing the CNF formula.
   */
  void initSolver(Problem& p) override;

  /**
   * @brief Binds a deadline so in-flight solve()/solveLimited() calls abort
   * once the timer expires (via CaDiCaL's terminator callback).
   * @param timer The deadline timer, or nullptr to clear.
   */
  void setTimer(const Timer* timer) override;

  /**
   * @brief Executes a resource-limited SAT solving routine using Cadical.
   * @param nbConflict The maximum number of conflicts allowed.
   * @return The status of the search (SAT, UNS, or UND).
   */
  Status solveLimited(int nbConflict) override;

  /**
   * @brief Executes a full, unlimited SAT solving routine using Cadical.
   * @return True if SAT, false if UNSAT.
   */
  bool solve() override;

  /**
   * @brief Enqueues a literal into the Cadical trail.
   * @param l The literal to enqueue.
   */
  void addLevelZero(Lit l) override;

  /**
   * @brief Checks if a variable has been assigned a truth value in Cadical.
   * @param v The variable to check.
   * @return True if assigned, false otherwise.
   */
  bool varIsAssigned(Var v) override;

  /**
   * @brief Triggers a solver restart in the Cadical engine.
   */
  void restart() override;

  /**
   * @brief Sets the current assumption stack.
   * @param assums The list of literals to assume.
   */
  void setAssumption(std::vector<Lit>& assums) override;

  /**
   * @brief Retrieves the current assumption stack.
   * @return A reference to the vector of assumed literals.
   */
  std::vector<Lit>& getAssumption() override;

  /**
   * @brief Pushes a literal onto the assumption stack.
   * @param l The literal to assume.
   */
  void pushAssumption(Lit l) override;

  /**
   * @brief Pops one or more literals from the assumption stack.
   * @param count The number of assumptions to remove.
   */
  void popAssumption(unsigned count) override;

  /**
   * @brief Clears the assumption stack.
   */
  void cleanAssumption() override;

  /**
   * @brief Prints the current assumption stack to the given stream.
   * @param out The output stream.
   */
  void displayAssumption(std::ostream& out) override;

  /**
   * @brief Sets whether the solver should construct a model upon a SAT result.
   * @param b True to construct the model.
   */
  void setNeedModel(bool b) override;

  /**
   * @brief Debugging utility that prints the current Cadical assignment trail.
   */
  void showTrail() override;

  /**
   * @brief Retrieves the extracted complete model from Cadical.
   * @return A reference to the boolean vector representing the model.
   */
  std::vector<bool>& getModel() override;

  /**
   * @brief Retrieves the unit clauses deduced at decision level 0.
   * @param[out] units The vector where units will be stored.
   */
  void getUnits(std::vector<Lit>& units) override;

  /**
   * @brief Extracts the unsatisfiable core after an UNSAT result.
   * @param[out] core The vector where the core literals will be stored.
   */
  void getCore(std::vector<Lit>& core) override;

  /**
   * @brief Adds a new permanent clause to the Cadical formula.
   * @param cl The vector of literals representing the clause.
   */
  void addClauseInit(std::vector<Lit>& cl) override;

  /**
   * @brief Sets the index limit for assumptions.
   * @param lastIndex The highest index to process.
   */
  void setLastIndexAssumption(int lastIndex) override;

  /**
   * @brief Temporarily forces Cadical to branch on specific variables next.
   * @param priority The vector of variables to prioritize.
   */
  void oncePriorityVar(std::vector<Var>& priority) override;

  /**
   * @brief Overrides the internal variable decision heap order in Cadical.
   * @param heapVar The new ordered list of variables.
   */
  void setHeapVariable(std::vector<Var>& heapVar) override;

  /**
   * @brief Modifies Cadical's polarity picking heuristic.
   * @param value True to reverse the default polarity.
   */
  void setReversePolarity(bool value) override;

  /**
   * @brief Configures Cadical for incremental solving.
   * @param m True to enable incremental mode.
   */
  inline void setIncrementalMode(const bool m) override {}

  /**
   * @brief Filters a set of variables, removing those that can be safely
   * flipped.
   *
   * @param[in,out] vars The set of variables to evaluate. Upon return, this
   *                     vector will only contain the variables that cannot
   *                     be flipped without altering satisfiability.
   */
  inline void removeFlippable(std::vector<Var>& vars) override {
    if (s.state() != CaDiCaL::State::SATISFIED) return;
    unsigned j = 0;
    for (unsigned i = 0; i < vars.size(); i++)
      if (!s.flippable(vars[i])) vars[j++] = vars[i];

    vars.resize(j);
  }  // removeFlippable
};

}  // namespace bipe