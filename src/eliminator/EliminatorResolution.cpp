/**
 * eliminator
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

#include "EliminatorResolution.hpp"

#include <algorithm>

#include "Degeneracy.hpp"

namespace bipe {
namespace eliminator {

/**
 * @brief EliminatorResolution::selectVarAndPop implementation.
 */
Var EliminatorResolution::selectVarAndPop(
    BVEHeap& heap, std::vector<int>& score, std::vector<bool>& inQueue,
    std::vector<std::vector<unsigned>>& occClauses) {
  while (!heap.empty()) {
    auto [s, v] = heap.top();
    heap.pop();
    if (!inQueue[v]) continue;  // variable already processed
    if (m_isUnit[v]) {          // fixed by unit propagation meanwhile: already
      inQueue[v] = false;       // recorded in `eliminated`, never re-eliminate
      continue;
    }
    if (s != score[v]) continue;  // stale entry — a fresher push exists
    return v;
  }
  return var_Undef;
}  // selectVarAndPop

/**
 * @brief EliminatorResolution::isForwardSubsumed implementation.
 *
 * Precondition: m_marked[m.intern()] == 1 for every literal m in the full
 * resolvent R = (clPos\{l}) ∪ tmp.  The caller sets/clears tmp marks.
 */
bool EliminatorResolution::isForwardSubsumed(
    const std::vector<Lit>& tmp, unsigned resolventSize,
    const std::vector<std::vector<Lit>>& clauses,
    const std::vector<std::vector<unsigned>>& occClauses) {
  if (tmp.empty()) return false;

  // Pick the literal in tmp with the fewest occurrences as pivot.
  Lit pivot = tmp[0];
  for (unsigned i = 1; i < tmp.size(); i++)
    if (occClauses[tmp[i].intern()].size() < occClauses[pivot.intern()].size())
      pivot = tmp[i];

  for (unsigned idx : occClauses[pivot.intern()]) {
    const std::vector<Lit>& C = clauses[idx];
    if (C.empty() || C.size() > resolventSize) continue;
    bool subsumed = true;
    for (const Lit& m : C)
      if (m_marked[m.intern()] <= 0) {
        subsumed = false;
        break;
      }
    if (subsumed) return true;
  }
  return false;
}  // isForwardSubsumed

/**
 * @brief EliminatorResolution::generateAllResolution implementation.
 */
bool EliminatorResolution::generateAllResolution(
    Var v, std::vector<std::vector<Lit>>& clauses,
    std::vector<std::vector<unsigned>>& occClauses,
    std::vector<std::vector<Lit>>& result) {
  Lit l = Lit::makeLitFalse(v);
  if (!occClauses[l.intern()].size() || !occClauses[(~l).intern()].size())
    return true;

  unsigned limit =
      occClauses[l.intern()].size() + occClauses[(~l).intern()].size();

  // Non-increasing mode: longest clause among those being resolved.  A resolvent
  // may not exceed it (so elimination can only shorten clauses), and the clause
  // count may not grow (enforced by the strict `limit` cap below).
  unsigned maxInputLen = 0;
  if (m_resolutionNonIncreasing) {
    for (auto idx : occClauses[l.intern()])
      if (clauses[idx].size() > maxInputLen) maxInputLen = clauses[idx].size();
    for (auto idx : occClauses[(~l).intern()])
      if (clauses[idx].size() > maxInputLen) maxInputLen = clauses[idx].size();
  }

  std::vector<Lit> tmp;
  tmp.reserve(occClauses.size());

  for (auto idxPos : occClauses[l.intern()]) {
    std::vector<Lit>& clPos = clauses[idxPos];
    for (auto& m : clPos)
      if (m != l) m_marked[m.intern()] = 1;

    bool tooLarge = false;
    unsigned currentPos = result.size();
    for (auto& idxNeg : occClauses[(~l).intern()]) {
      std::vector<Lit>& clNeg = clauses[idxNeg];
      bool isTaut = false;

      tmp.resize(0);
      for (auto& m : clNeg) {
        if (m == ~l) continue;
        if ((isTaut = (m_marked[(~m).intern()] > 0))) break;
        if (m_marked[m.intern()] <= 0) tmp.push_back(m);
      }

      if (isTaut) continue;

      // Self-subsumption: clNeg\{~l} ⊆ clPos\{l} → resolvent = clPos\{l}.
      if (!tmp.size()) {
        result.resize(currentPos);
        result.push_back(std::vector<Lit>());
        result.back().reserve(clPos.size() - 1);
        for (auto& m : clPos)
          if (m != l) result.back().push_back(m);
        break;
      }

      // Temporarily mark tmp so m_marked covers the full resolvent R.
      for (auto& m : tmp) m_marked[m.intern()] = 1;
      unsigned resolventSize = (unsigned)(clPos.size() - 1 + tmp.size());

      // Resolvent-length caps -> reject the elimination (variable stays).
      //  (a) Arjun-style FIXED cap (--bveresolvmaxsz): bound clause length so the
      //      iterated loop keeps removing variables.  Enforced in every mode.
      //  (b) Legacy strict cap (maxClauseLen+2): only in non-growth mode, where
      //      the global budget (acceptByBudget) does not bound size.
      if ((m_maxResolventLen > 0 &&
           resolventSize > (unsigned)m_maxResolventLen) ||
          (!m_resolutionGrowth && resolventSize > m_largerClauses)) {
        for (auto& m : tmp) m_marked[m.intern()] = 0;
        tooLarge = true;
        break;
      }

      bool subsumed =
          isForwardSubsumed(tmp, resolventSize, clauses, occClauses);
      for (auto& m : tmp) m_marked[m.intern()] = 0;

      if (!subsumed) {
        // Non-increasing length rule: a kept resolvent must not be longer than
        // the longest clause being resolved (elimination can only shrink).
        if (m_resolutionNonIncreasing && resolventSize > maxInputLen) {
          tooLarge = true;
          break;
        }
        result.push_back(std::vector<Lit>());
        result.back().reserve(resolventSize);
        for (auto& m : clPos)
          if (m != l) result.back().push_back(m);
        for (auto& m : tmp) result.back().push_back(m);
      }
    }

    for (auto& m : clPos) m_marked[m.intern()] = 0;
    // Per-variable growth cap.  OFF: strict no-growth (resolvents <= removed
    // clauses).  ON: allow each variable to add up to m_resolutionGrow clauses,
    // exactly like CMS/Arjun's `grow`.  This per-variable bound is what keeps a
    // single high-degree variable from exploding even when the global budget
    // (acceptByBudget) still has room.
    // Non-increasing mode forces the strict no-growth count rule (<= limit),
    // overriding the growth budget / per-variable grow allowance.
    unsigned cap = (m_resolutionGrowth && !m_resolutionNonIncreasing)
                       ? limit + (unsigned)m_resolutionGrow
                       : limit;
    if (result.size() > cap) return false;
    if (tooLarge) return false;
  }

  return true;
}  // generateAllResolution

/**
 * @brief EliminatorResolution::backwardSubsumeAndStrengthen implementation.
 *
 * For each new resolvent R, scan existing clauses D that share at least one
 * literal with R (via the pivot occurrence list).  Uses the signed m_marked
 * scheme: +1 for literals in R, -1 for their negations.
 *
 * - Full subsumption (R ⊆ D): delete D.
 * - Strengthening (exactly one literal m ∈ D has ~m ∈ R): remove m from D;
 *   if D becomes unit, push to `units`.
 */
void EliminatorResolution::backwardSubsumeAndStrengthen(
    const std::vector<unsigned>& newIdxs,
    std::vector<std::vector<Lit>>& clauses,
    std::vector<std::vector<unsigned>>& occClauses,
    std::vector<unsigned>& freePlace, std::vector<Lit>& units) {
  for (unsigned posR : newIdxs) {
    std::vector<Lit>& R = clauses[posR];
    if (R.empty()) continue;

    // Mark: +1 for m ∈ R, -1 for ~m.
    for (const Lit& m : R) {
      m_marked[m.intern()] = 1;
      m_marked[(~m).intern()] = -1;
    }

    // Pivot: literal in R with fewest occurrences.
    Lit pivot = R[0];
    for (unsigned i = 1; i < R.size(); i++)
      if (occClauses[R[i].intern()].size() < occClauses[pivot.intern()].size())
        pivot = R[i];

    // Collect indices to process (avoid iterator invalidation).
    std::vector<unsigned> candidates(occClauses[pivot.intern()]);
    for (unsigned posD : candidates) {
      if (posD == posR) continue;
      std::vector<Lit>& D = clauses[posD];
      if (D.empty() || D.size() <= R.size()) continue;

      Lit strengthenLit = lit_Undef;
      bool ok = true;
      for (const Lit& m : D) {
        signed char mk = m_marked[m.intern()];
        if (mk == 1) continue;  // m ∈ R
        if (mk == -1) {         // ~m ∈ R → candidate for strengthening
          if (strengthenLit != lit_Undef) {
            ok = false;
            break;
          }
          strengthenLit = m;
        } else {
          ok = false;
          break;  // m unrelated to R
        }
      }
      if (!ok) continue;

      if (strengthenLit == lit_Undef) {
        // Full subsumption: delete D.
        for (const Lit& m : D) removeOcc(occClauses[m.intern()], posD);
        D.clear();
        freePlace.push_back(posD);
      } else {
        // Strengthen D by removing strengthenLit.
        removeOcc(occClauses[strengthenLit.intern()], posD);
        unsigned j = 0;
        while (j < D.size() && D[j] != strengthenLit) j++;
        D[j] = D.back();
        D.pop_back();
        if (D.size() == 1) units.push_back(D[0]);
      }
    }

    // Unmark R.
    for (const Lit& m : R) {
      m_marked[m.intern()] = 0;
      m_marked[(~m).intern()] = 0;
    }
  }
}  // backwardSubsumeAndStrengthen

/**
 * @brief EliminatorResolution::propagateUnits implementation.
 *
 * Propagates unit literals, cascading when clauses are shortened to size 1.
 * Re-queues variables affected by clause removal into the BVE worklist.
 */
void EliminatorResolution::propagateUnits(
    std::vector<Lit>& units, std::vector<std::vector<Lit>>& clauses,
    std::vector<std::vector<unsigned>>& occClauses,
    std::vector<unsigned>& freePlace, std::vector<Lit>& eliminated,
    std::vector<Var>& inProcess, std::vector<bool>& inQueue,
    const std::vector<bool>& isInput) {
  while (!units.empty()) {
    Lit l = units.back();
    units.pop_back();
    if (m_isUnit[l.var()]) continue;

    m_isUnit[l.var()] = true;
    eliminated.push_back(l);

    // Delete clauses satisfied by l.
    for (unsigned idx : occClauses[l.intern()]) {
      std::vector<Lit>& C = clauses[idx];
      if (C.empty()) continue;
      for (const Lit& m : C)
        if (m != l) removeOcc(occClauses[m.intern()], idx);
      C.clear();
      freePlace.push_back(idx);
    }
    occClauses[l.intern()].clear();

    // Shorten clauses containing ~l.
    for (unsigned idx : occClauses[(~l).intern()]) {
      std::vector<Lit>& C = clauses[idx];
      if (C.empty()) continue;
      // Remove ~l in-place via swap-with-last.
      for (unsigned i = 0; i < C.size(); i++) {
        if (C[i] == ~l) {
          C[i] = C.back();
          C.pop_back();
          break;
        }
      }
      if (C.size() == 1) {
        units.push_back(C[0]);
      } else {
        for (const Lit& m : C) {
          Var w = m.var();
          if (!m_isUnit[w] && !inQueue[w] && !isInput[w]) {
            inQueue[w] = true;
            inProcess.push_back(w);
          }
        }
      }
    }
    occClauses[(~l).intern()].clear();
  }
}  // propagateUnits

/**
 * @brief EliminatorResolution::eliminate implementation.
 */
void EliminatorResolution::eliminate(
    unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
    std::vector<Var>& input, std::vector<Lit>& eliminated, bool verbose,
    unsigned limitNbClauses, const Timer& timer, const OptionEliminator& opt,
    int growOverride) {
  // Prepare markers.
  m_marked.assign((nbVar + 1) << 1, 0);

  m_isUnit.assign(nbVar + 1, false);
  for (const Lit& l : eliminated) m_isUnit[l.var()] = true;

  // Build occurrence list.
  std::vector<unsigned> freePlace;
  std::vector<std::vector<unsigned>> occClauses((nbVar + 1) << 1);
  m_largerClauses = 0;
  for (unsigned i = 0; i < clauses.size(); i++) {
    if (!clauses[i].size()) {
      freePlace.push_back(i);
      continue;
    }
    if (clauses[i].size() > m_largerClauses)
      m_largerClauses = clauses[i].size();
    for (const Lit& l : clauses[i]) occClauses[l.intern()].push_back(i);
  }
  // Allow resolvents slightly larger than the current maximum.
  m_largerClauses += 2;

  // Configure growth-aware acceptance (heuristic only, opt-in).  Budgets are
  // taken relative to the formula size at the start of the resolution pass (i.e.
  // after the gate pass), mirroring EliminatorGates' budget setup.
  m_resolutionGrowth = opt.resolutionGrowth.get();
  // Staged schedule (Arjun --iter1grow/--iter2grow): a caller-supplied grow
  // overrides the static resolution-grow for this phase.
  m_resolutionGrow =
      (growOverride >= 0) ? growOverride : opt.resolutionGrow.get();
  m_resolutionNonIncreasing = opt.resolutionNonIncreasing.get();
  m_maxResolventLen = opt.bveMaxResolventLen.get();
  m_costMetric = opt.costMetric.get();
  if (m_resolutionGrowth) {
    long long initClauses = 0, initLits = 0;
    for (const auto& cl : clauses)
      if (cl.size()) {
        initClauses++;
        initLits += (long long)cl.size();
      }
    double budget = opt.growthBudget.get();
    if (budget < 0) budget = 0;
    m_curClauses = initClauses;
    m_curLits = initLits;
    m_clauseBudget = (long long)(budget * (double)initClauses);
    m_litBudget = (long long)(budget * (double)initLits);
  }

  // Configure the fill-based elimination guard (heuristic only, opt-in).  The
  // fill tolerance adapts to the formula's estimated treewidth (degeneracy):
  // aggressive when already wide, conservative when narrow.
  m_limitElimFill = opt.limitElimFill.get();
  m_maxFill = opt.maxFill.get();
  m_treewidthFactor = opt.treewidthFactor.get();
  m_effectiveMaxFill = m_maxFill;
  if (m_limitElimFill) {
    buildPrimalGraph(nbVar, clauses);
    m_fillMark.assign(nbVar + 1, 0);
    unsigned tw = estimateDegeneracy(m_primalNeighbors);
    long long adaptive = (long long)(m_treewidthFactor * (double)tw + 0.5);
    if (adaptive > m_effectiveMaxFill) m_effectiveMaxFill = adaptive;
    if (verbose)
      std::cout << "c [ELIMINATOR] estimated treewidth (degeneracy): " << tw
                << " -> effective max-fill: " << m_effectiveMaxFill << "\n";
  }

  // Compute the set of variables to eliminate (output \ already-eliminated).
  std::vector<bool> isInput((nbVar + 1), false);
  for (const Var& v : input) isInput[v] = true;
  for (const Lit& l : eliminated) isInput[l.var()] = true;

  std::vector<Var> inProcess;
  for (unsigned i = 1; i <= nbVar; i++)
    if (!isInput[i]) inProcess.push_back(i);

  std::vector<bool> inQueue(nbVar + 1, false);
  for (Var w : inProcess) inQueue[w] = true;

  // Build initial score table and lazy min-heap.
  // Pure literals (one polarity absent) get score 0 and are selected first;
  // generateAllResolution handles them correctly (returns true immediately).
  std::vector<int> varScore(nbVar + 1, 0);
  BVEHeap heap;
  for (Var w : inProcess) {
    Lit lp = Lit::makeLitTrue(w);
    int s = (int)(occClauses[lp.intern()].size() *
                  occClauses[(~lp).intern()].size());
    varScore[w] = s;
    heap.push({s, w});
  }

  // Single worklist loop: re-queues affected variables on each elimination.
  while (!timer.isTimeout() && !heap.empty()) {
    Var v = selectVarAndPop(heap, varScore, inQueue, occClauses);
    if (v == var_Undef) break;
    inQueue[v] = false;

    std::vector<std::vector<Lit>> allResolution;
    if (!generateAllResolution(v, clauses, occClauses, allResolution)) continue;

    // Fill guard: reject eliminating v if the fill-in it adds among its
    // neighbours exceeds the tolerance.  Skipping here drops v exactly like a
    // generateAllResolution failure (it may be re-queued later via `affected`).
    if (m_limitElimFill && !respectsFillGuard(v)) continue;

    // Growth-budget acceptance: reject eliminations that would push the formula
    // past the configured budget (updates the running total on acceptance).
    if (m_resolutionGrowth &&
        !acceptByBudget(v, allResolution, clauses, occClauses))
      continue;

    eliminated.push_back(Lit::makeLitFalse(v));
    m_isUnit[v] = true;

    // Collect affected variables before modifying clause lists.
    // Eagerly set inQueue to deduplicate the affected vector.
    std::vector<Var> affected;
    for (unsigned ite = 0; ite < 2; ite++) {
      Lit l = Lit::makeLit(v, ite);
      for (unsigned idx : occClauses[l.intern()])
        for (const Lit& m : clauses[idx])
          if (m.var() != v && !inQueue[m.var()]) {
            inQueue[m.var()] = true;
            affected.push_back(m.var());
          }
    }

    // Remove old clauses containing v.
    for (unsigned ite = 0; ite < 2; ite++) {
      Lit l = Lit::makeLit(v, ite);
      for (unsigned idx : occClauses[l.intern()]) {
        for (const Lit& m : clauses[idx])
          if (m != l) removeOcc(occClauses[m.intern()], idx);
        clauses[idx].clear();
        freePlace.push_back(idx);
      }
      occClauses[l.intern()].clear();
    }

    // Add resolvents; unit resolvents go to propagation queue.
    std::vector<Lit> units;
    std::vector<unsigned> newIdxs;
    for (const std::vector<Lit>& cl : allResolution) {
      if (cl.size() == 1) {
        units.push_back(cl[0]);
        continue;
      }
      unsigned pos;
      if (!freePlace.empty()) {
        pos = freePlace.back();
        freePlace.pop_back();
      } else {
        pos = clauses.size();
        clauses.push_back(std::vector<Lit>());
      }
      clauses[pos] = cl;
      for (const Lit& l : cl) occClauses[l.intern()].push_back(pos);
      newIdxs.push_back(pos);
      for (const Lit& m : cl)
        if (m.var() != v && !inQueue[m.var()]) {
          inQueue[m.var()] = true;
          affected.push_back(m.var());
        }
    }

    // Record the fill-in edges introduced by the resolvents.  Edge removals
    // (eliminating v, subsumption, strengthening) are intentionally ignored so
    // the tracked degree stays a monotone upper bound, as in the gate pass.
    if (m_limitElimFill) updatePrimalGraph(allResolution);

    backwardSubsumeAndStrengthen(newIdxs, clauses, occClauses, freePlace,
                                 units);
    size_t beforePropSize = inProcess.size();
    propagateUnits(units, clauses, occClauses, freePlace, eliminated, inProcess,
                   inQueue, isInput);
    // Push heap entries for variables re-queued by propagateUnits.
    for (size_t k = beforePropSize; k < inProcess.size(); k++) {
      Var w = inProcess[k];
      Lit lw = Lit::makeLitTrue(w);
      int sw = (int)(occClauses[lw.intern()].size() *
                     occClauses[(~lw).intern()].size());
      varScore[w] = sw;
      heap.push({sw, w});
    }

    // Re-queue variables whose occurrence lists changed.
    // inQueue is already set for each w in affected (set at collection time).
    for (Var w : affected) {
      if (m_isUnit[w] || isInput[w]) {
        inQueue[w] = false;
        continue;
      }
      Lit lw = Lit::makeLitTrue(w);
      int sw = (int)(occClauses[lw.intern()].size() *
                     occClauses[(~lw).intern()].size());
      varScore[w] = sw;
      heap.push({sw, w});
      inProcess.push_back(w);
    }
  }
}  // eliminate

/**
 * @brief EliminatorResolution::buildPrimalGraph implementation.
 */
void EliminatorResolution::buildPrimalGraph(
    unsigned nbVar, const std::vector<std::vector<Lit>>& clauses) {
  m_primalNeighbors.assign(nbVar + 1, std::vector<Var>());
  for (auto& cl : clauses)
    for (unsigned i = 0; i < cl.size(); i++)
      for (unsigned j = i + 1; j < cl.size(); j++)
        insertPrimalEdge(cl[i].var(), cl[j].var());
}  // buildPrimalGraph

/**
 * @brief EliminatorResolution::insertPrimalEdge implementation.
 */
bool EliminatorResolution::insertPrimalEdge(Var u, Var v) {
  if (u == v) return false;

  auto insertSorted = [](std::vector<Var>& vec, Var x) -> bool {
    auto it = std::lower_bound(vec.begin(), vec.end(), x);
    if (it != vec.end() && *it == x) return false;
    vec.insert(it, x);
    return true;
  };

  bool newEdge = insertSorted(m_primalNeighbors[u], v);
  insertSorted(m_primalNeighbors[v], u);
  return newEdge;
}  // insertPrimalEdge

/**
 * @brief EliminatorResolution::updatePrimalGraph implementation.
 */
void EliminatorResolution::updatePrimalGraph(
    const std::vector<std::vector<Lit>>& resolvents) {
  for (const std::vector<Lit>& cl : resolvents)
    for (unsigned i = 0; i < cl.size(); i++)
      for (unsigned j = i + 1; j < cl.size(); j++)
        insertPrimalEdge(cl[i].var(), cl[j].var());
}  // updatePrimalGraph

/**
 * @brief EliminatorResolution::respectsFillGuard implementation.
 *
 * Accept eliminating v if its fill-in (new edges among its neighbours) is
 * within m_effectiveMaxFill.  A degree-d variable can add at most d(d-1)/2
 * edges, so when that bound already fits the tolerance the fill-in need not be
 * computed.
 */
bool EliminatorResolution::respectsFillGuard(Var v) {
  const size_t d = m_primalNeighbors[v].size();
  const long long maxEdges = (long long)d * (long long)(d - 1) / 2;
  if (maxEdges <= m_effectiveMaxFill) return true;
  return eliminationFillIn(m_primalNeighbors, v, m_fillMark) <= m_effectiveMaxFill;
}  // respectsFillGuard

/**
 * @brief EliminatorResolution::acceptByBudget implementation.
 */
bool EliminatorResolution::acceptByBudget(
    Var v, const std::vector<std::vector<Lit>>& resolvents,
    const std::vector<std::vector<Lit>>& clauses,
    const std::vector<std::vector<unsigned>>& occClauses) {
  // Cost of the clauses currently containing v (these get removed).
  long long removedClauses = 0, removedLits = 0;
  for (unsigned ite = 0; ite < 2; ite++) {
    Lit l = Lit::makeLit(v, ite);
    for (unsigned idx : occClauses[l.intern()]) {
      removedClauses++;
      removedLits += (long long)clauses[idx].size();
    }
  }

  // Cost of the resolvents that replace them.
  long long addedClauses = (long long)resolvents.size(), addedLits = 0;
  for (const auto& r : resolvents) addedLits += (long long)r.size();

  long long deltaClauses = addedClauses - removedClauses;
  long long deltaLits = addedLits - removedLits;

  if (m_costMetric == COST_CLAUSES) {
    if (m_curClauses + deltaClauses > m_clauseBudget) return false;
  } else {
    if (m_curLits + deltaLits > m_litBudget) return false;
  }

  // Accepted: bump the (conservative) running totals.
  m_curClauses += deltaClauses;
  m_curLits += deltaLits;
  return true;
}  // acceptByBudget

}  // namespace eliminator
}  // namespace bipe
