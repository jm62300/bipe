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
// #include <bits/stdint-uintn.h>
#include "src/solver/WrapperCadical.hpp"

#include <chrono>
#include <iostream>
#include <typeinfo>
#include <vector>

#include "3rdParty/glucose-3.0/core/Solver.h"
#include "3rdParty/glucose-3.0/core/SolverTypes.h"
#include "3rdParty/glucose-3.0/mtl/Vec.h"
#include "src/utils/Problem.hpp"
#include "src/utils/ProblemTypes.hpp"

namespace bipe {

/**
 * @brief WrapperCadical::reinitCadical implementation.
 *
 */
void WrapperCadical::reinitCadical() {
  std::cout << "c [SOLVER BIPE] Rebuild CaDiCaL\n";
  s.~Solver();
  new (&s) CaDiCaL::Solver();
  s.set("inprocessing", 0);
  s.set("reduceinit", 1000);
  s.set("reducefactor", 10);
  s.set("reducetier1glue", 1);
  s.declare_more_variables(m_nbVariable + 1);
  for (const auto& cl : m_clauses) {
    for (auto l : cl) s.add(l.human());
    s.add(0);
  }

  // Rebuilding the solver dropped the terminator connection: restore it so the
  // deadline keeps being honoured across reinitialisations.
  if (m_terminator.m_timer) s.connect_terminator(&m_terminator);
}  // reinitCadical

/**
 * @brief WrapperCadical::initSolver implementation.
 */
void WrapperCadical::initSolver(Problem& pcnf) {
  m_nbVariable = pcnf.getNbVar();
  m_clauses = pcnf.getClauses();

  s.set("inprocessing", 0);
  s.set("reduceinit", 1000);
  s.set("reducefactor", 10);
  s.set("reducetier1glue", 1);
  s.options();

  s.declare_more_variables(m_nbVariable);
  for (auto& cl : m_clauses) {
    for (auto& l : cl) s.add(l.human());
    s.add(0);
  }

  m_isInAssumption.resize(pcnf.getNbVar() + 1, 0);
}  // initSolver

/**
 * @brief WrapperCadical::setTimer implementation.
 */
void WrapperCadical::setTimer(const Timer* timer) {
  m_terminator.m_timer = timer;
  if (timer)
    s.connect_terminator(&m_terminator);
  else
    s.disconnect_terminator();
}  // setTimer

/**
 * @brief WrapperCadical::uncheckedEnqueue implementation.
 */
void WrapperCadical::addLevelZero(Lit l) {
  s.clause(l.human());
  m_clauses.push_back({l});
}  // uncheckedEnqueue

/**
 * @brief WrapperCadical::solve implementation.
 */
bool WrapperCadical::solve() {
  s.limit("conflicts", -1);
  int ret = s.solve();
  if (ret == 10) manageModel();
  return ret == 10;
}  // solve

/**
 * @brief WrapperCadical::addClauseInit implementation.
 */
void WrapperCadical::addClauseInit(std::vector<Lit>& cl) {
  for (auto& l : cl) s.add(l.human());
  s.add(0);
}  // addClauseInit

/**
 * @brief WrapperCadical::setLastIndexAssumption implementation.
 */
void WrapperCadical::setLastIndexAssumption(int lastIndex) {
}  // setLastIndexAssumption

/**
 * @brief WrapperCadical::solveLimited implementation.
 */
Status WrapperCadical::solveLimited(int nbConflict) {
  if (s.redundant() >
      (int64_t)(m_cadicalRedundantLimitFactor * m_clauses.size()))
    reinitCadical();

  s.limit("conflicts", nbConflict > 0 ? nbConflict : -1);
  int ret = s.solve();
  if (ret == 10) {
    manageModel();
    return SAT;
  }
  if (ret == 20) {
    for (auto& l : m_assumption)
      if (s.failed(l.human())) m_core.push_back(~l);
    return UNS;
  }
  return UND;
}  // solveLimited

/**
 * @brief WrapperGlucose::showTrail implementation.
 */
void WrapperCadical::showTrail() {
  for (int i = 1; i <= m_nbVariable; i++)
    if (s.fixed(i)) std::cout << s.fixed(i) * i << ' ';
  std::cout << '\n';
}  // showTrail

/**
 * @brief WrapperGlucose::setReversePolarity implementation.
 */
void WrapperCadical::setReversePolarity(bool value) {
  m_reversePolarity = value;
}  // setReversePolarity

/**
 * @brief WrapperCadical::getUnits implementation.
 */
void WrapperCadical::getUnits(std::vector<Lit>& units) {
  for (unsigned i = 1; i <= m_nbVariable; i++)
    if (s.fixed(i)) units.push_back(Lit::makeLit(i, s.fixed(i) == -1));
}  // getUnits

/**
 * @brief WrapperGlucose::varIsAssigned implementation.
 */
bool WrapperCadical::varIsAssigned(Var v) {
  return s.fixed(v);
}  // varIsAssigned

/**
 * @brief WrapperGlucose::restart implementation.
 */
void WrapperCadical::restart() {}  // restart

/**
 * @brief WrapperGlucose::setAssumption implementation.
 */
void WrapperCadical::setAssumption(std::vector<Lit>& assums) {
  s.reset_assumptions();
  for (auto& l : assums) s.assume(l.human());
  m_assumption = assums;
}  // setAssumption

/**
 * @brief WrapperCadical::getAssumption implementation.
 */
std::vector<Lit>& WrapperCadical::getAssumption() {
  return m_assumption;
}  // getAssumption

/**
 * @brief WrapperCadical::displayAssumption implementation.
 */
void WrapperCadical::displayAssumption(std::ostream& out) {
  for (auto& v : m_assumption) std::cout << v << ' ';
  std::cout << '\n';
}  // displayAssumption

/**
 * @brief WrapperCadical::setNeedModel implementation.
 */
void WrapperCadical::setNeedModel(bool b) { m_needModel = b; }  // setNeedModel

/**
 * @brief WrapperCadical::getCore implementation.
 */
void WrapperCadical::getCore(std::vector<Lit>& core) {
  core = m_core;
}  // getCore

/**
 * @brief WrapperCadical::getModel implementation.
 */
std::vector<bool>& WrapperCadical::getModel() {
  assert(m_needModel);
  return m_model;
}  // getModel

/**
 * @brief WrapperCadical::pushAssumption implementation.
 */
void WrapperCadical::pushAssumption(Lit l) {
  m_isInAssumption[l.var()] = 1 + l.sign();
  m_assumption.push_back(l);
  s.assume(l.human());
}  // pushAssumption

/**
 * @brief WrapperCadical::popAssumption implementation.
 */
void WrapperCadical::popAssumption(unsigned count) {
  for (unsigned i = m_assumption.size() - count; i < m_assumption.size(); i++) {
    assert(m_isInAssumption[m_assumption[i].var()]);
    m_isInAssumption[m_assumption[i].var()] = 0;
  }

  s.reset_assumptions();
  m_assumption.resize(m_assumption.size() - count);
  for (auto& l : m_assumption) s.assume(l.human());
}  // popAssumption

/**
 * @brief WrapperCadical::oncePriorityVar implementation.
 */
void WrapperCadical::oncePriorityVar(std::vector<Var>& priority) {}

/**
 * @brief WrapperCadical::setHeapVariable implementation.
 */
void WrapperCadical::setHeapVariable(std::vector<Var>& heapVar) {

}  // setHeapVariable

/**
 * @brief WrapperCadical::cleanAssumption implementation.
 */
void WrapperCadical::cleanAssumption() {
  for (auto& l : m_assumption) m_isInAssumption[l.var()] = false;
  s.reset_assumptions();
  m_assumption.clear();
}  // cleanAssumption

}  // namespace bipe