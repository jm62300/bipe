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
#include "OracleVivification.hpp"

#include <chrono>

#include "src/solver/WrapperSolver.hpp"
#include "src/utils/Problem.hpp"

namespace bipe {
namespace reducer {

/**
 * @brief OracleVivification::OracleVivification implementation.
 */
OracleVivification::OracleVivification(std::ostream& out,
                                       const std::string& solverName)
    : m_out(out), m_solverName(solverName) {}

/**
 * @brief OracleVivification::run implementation.
 */
void OracleVivification::run(unsigned nbVar,
                             std::vector<std::vector<Lit>>& clauses,
                             int maxConflict, double maxTimeSec, bool useCache,
                             bool giveUp, bool verbose, const Timer& timer) {
  // CUMULATIVE wall-time budget (Arjun/CMS oracle-budget analogue): oracle-vivif
  // is re-run every round of the eliminate/reduce loop, so a per-pass cap would
  // still let it consume rounds*cap seconds.  m_spentSec accumulates across all
  // run() calls of one preprocessing; once the total budget is reached the pass
  // becomes a no-op.  Stopping early only leaves clauses un-shortened — the
  // model set (and the count) is unaffected.  maxTimeSec <= 0 means unlimited.
  const auto passStart = std::chrono::steady_clock::now();
  auto passElapsed = [&]() {
    std::chrono::duration<double> el =
        std::chrono::steady_clock::now() - passStart;
    return el.count();
  };
  auto budgetExhausted = [&]() {
    return maxTimeSec > 0.0 && (m_spentSec + passElapsed()) >= maxTimeSec;
  };
  if (maxTimeSec > 0.0 && m_spentSec >= maxTimeSec) {
    if (verbose)
      m_out << "c [ORACLE-VIVIF] budget exhausted (" << m_spentSec
            << "s) - skipped\n";
    return;
  }
  // No-progress give-up: once a full pass removes nothing, stop running oracle
  // vivification for the rest of this preprocessing (it is re-run every round
  // and a formula it cannot shorten now it will not shorten on the next round
  // either; on one instance this otherwise burned ~10s/round removing 0).
  if (m_giveUp) return;
  const unsigned removedBefore = m_nbRemovedLit + m_nbUnits;
  // Load the solver once with the ORIGINAL formula (human-int form).  Because
  // every redundant-literal removal preserves logical equivalence, the solver
  // never needs updating: its UNSAT verdicts remain valid for every
  // intermediate formula.
  std::vector<std::vector<int>> intCls;
  intCls.reserve(clauses.size());
  for (auto& C : clauses) {
    if (C.empty()) continue;
    intCls.emplace_back();
    intCls.back().reserve(C.size());
    for (Lit l : C) intCls.back().push_back(l.human());
  }

  Problem p((int)nbVar, intCls, std::vector<int>(), std::vector<int>());
  WrapperSolver* solver = WrapperSolver::makeWrapperSolver(m_solverName, m_out);
  solver->initSolver(p);
  // Bound every SAT call by the preproc deadline.
  solver->setTimer(&timer);
  // Need models so satisfying assignments can be cached (CMS oracle-vivif keeps
  // a pool of models and answers many queries without a SAT call).
  solver->setNeedModel(useCache);
  solver->setIncrementalMode(true);

  // Model cache: each entry is a model of the (original) formula, var-indexed
  // 1..nbVar.  Every literal removal preserves the model set, so these stay
  // valid throughout.  A query "C satisfied only through C[i]" is SAT as soon as
  // some cached model makes C[i] true and every other C[j] false — no solve.
  std::vector<std::vector<char>> modelCache;
  const size_t cacheMax = 64;
  size_t cacheNext = 0;

  auto modelSatisfies = [&](const std::vector<char>& m,
                            const std::vector<Lit>& a) {
    for (Lit l : a)
      if ((m[l.var()] != 0) == (bool)l.sign()) return false;  // l not satisfied
    return true;
  };
  auto cacheHit = [&](const std::vector<Lit>& a) {
    // Scan newest-first (most likely to satisfy a fresh query).
    for (size_t k = modelCache.size(); k-- > 0;)
      if (modelSatisfies(modelCache[k], a)) return true;
    return false;
  };
  auto storeModel = [&]() {
    std::vector<bool>& mv = solver->getModel();
    std::vector<char> m(nbVar + 1, 0);
    for (unsigned v = 1; v <= nbVar && v < mv.size(); v++) m[v] = mv[v] ? 1 : 0;
    if (modelCache.size() < cacheMax) {
      modelCache.push_back(std::move(m));
    } else {
      modelCache[cacheNext] = std::move(m);
      cacheNext = (cacheNext + 1) % cacheMax;
    }
  };

  std::vector<Lit> assums;
  for (unsigned ci = 0; ci < clauses.size() && !timer.isTimeout(); ci++) {
    if ((ci & 0x3f) == 0 && budgetExhausted()) break;
    std::vector<Lit>& C = clauses[ci];
    if (C.size() < 2) continue;

    unsigned i = 0;
    while (i < C.size() && C.size() > 1) {
      if (timer.isTimeout()) break;

      // Assumptions encoding "C is satisfied only through C[i]":
      //   C[i] true, every other current literal of C false.
      assums.clear();
      assums.push_back(C[i]);
      for (unsigned j = 0; j < C.size(); j++)
        if (j != i) assums.push_back(~C[j]);

      // Cache: a stored model satisfying the assumptions proves SAT ⇒ keep C[i].
      if (useCache && cacheHit(assums)) {
        m_nbCacheHits++;
        i++;
        continue;
      }

      solver->setAssumption(assums);
      // UNSAT proof ⇒ no model satisfies C via C[i] alone ⇒ C[i] redundant.
      // UND (budget exhausted) or SAT ⇒ keep the literal (conservative).
      Status st = solver->solveLimited(maxConflict);
      if (st == Status::UNS) {
        C[i] = C.back();
        C.pop_back();
        m_nbRemovedLit++;
        // re-test the literal now occupying position i
      } else {
        if (st == Status::SAT && useCache) storeModel();
        i++;
      }
    }
    if (C.size() == 1) m_nbUnits++;
  }

  solver->cleanAssumption();
  delete solver;

  m_spentSec += passElapsed();
  // If this pass shortened nothing, give up for the rest of the preproc.
  if (giveUp && m_nbRemovedLit + m_nbUnits == removedBefore) m_giveUp = true;

  if (verbose)
    m_out << "c [ORACLE-VIVIF] #lit-rm: " << m_nbRemovedLit
          << " #unit-clauses: " << m_nbUnits
          << " #cache-hits: " << m_nbCacheHits << " (cumulative " << m_spentSec
          << "s)" << (m_giveUp ? " [give-up: no progress]" : "") << "\n";
}  // run

}  // namespace reducer
}  // namespace bipe
