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

#include "EliminatorGates.hpp"

#include <algorithm>
#include <functional>
#include <queue>
#include <utility>

#include "Degeneracy.hpp"

namespace bipe {
namespace eliminator {

/**
 * @brief EliminatorGates::EliminatorGates implementation.
 *
 */
EliminatorGates::EliminatorGates() {
  assert(LIMIT_XOR_SIZE < 10);  // don't be stupid.

  std::cout << "c [ELIMINATOR GATES] Constructor\n";

  // generate the lookup table.
  for (unsigned i = 0; i < (1 << LIMIT_XOR_SIZE); i++) {
    // count the number of bit.
    unsigned count = 0;
    unsigned tmp = i;
    while (tmp) {
      if (tmp & 1) count++;
      tmp >>= 1;
    }

    m_lookupTable[i] = count;
  }
}  // constructor

/**
 * @brief EliminatorGates::eliminateDac implementation.
 *
 */
void EliminatorGates::eliminate(unsigned nbVar,
                                std::vector<std::vector<Lit>>& clauses,
                                std::vector<Gate>& dac,
                                std::vector<Lit>& eliminated, bool verbose,
                                unsigned limitNbClauses, const Timer& timer,
                                const OptionEliminator& opt) {
  m_markedCanBeUsed.resize((nbVar + 1) << 1, false);
  for (unsigned i = 0; i < m_markedCanBeUsed.size(); i++)
    m_markedCanBeUsed[i] = false;

  m_marked.resize((nbVar + 1) << 1, 0);
  for (unsigned i = 0; i < m_marked.size(); i++) m_marked[i] = 0;

  m_isUnit.resize(nbVar + 1, false);
  for (unsigned i = 0; i < m_isUnit.size(); i++) m_isUnit[i] = false;
  for (auto& l : eliminated) m_isUnit[l.var()] = true;

  m_newlyReady.clear();
  m_newClauses.clear();

  // get the unit literals.
  std::vector<Lit> units;
  for (auto& g : dac) {
    if (g.type == RM) continue;
    if (g.type == UNIT) {
      units.push_back(g.output);
      g.type = RM;
    }
    if (g.type == AND)  // flip AND to OR
    {
      g.type = OR;
      g.output = ~g.output;
      for (auto& l : g.input) l = ~l;
    }
  }

  // create information about the DAC.
  std::vector<unsigned> parentCounter(nbVar + 1, 0);
  std::vector<std::vector<unsigned>> occDac((nbVar + 1) << 1,
                                            std::vector<unsigned>());
  std::vector<std::vector<unsigned>> gatesByOutputVar(nbVar + 1);
  for (unsigned i = 0; i < dac.size(); i++) {
    if (dac[i].type == RM) continue;
    occDac[dac[i].output.intern()].push_back(i);
    gatesByOutputVar[dac[i].output.var()].push_back(i);
    for (auto& l : dac[i].input) {
      occDac[l.intern()].push_back(i);
      parentCounter[l.var()]++;
    }
  }

  // create information about the clauses.
  std::vector<unsigned> freePlace;
  std::vector<std::vector<unsigned>> occClauses((nbVar + 1) << 1,
                                                std::vector<unsigned>());
  long long initLits = 0;
  for (unsigned i = 0; i < clauses.size(); i++) {
    std::vector<Lit>& cl = clauses[i];
    if (!cl.size()) freePlace.push_back(i);
    initLits += (long long)cl.size();
    for (unsigned j = 0; j < cl.size(); j++)
      occClauses[cl[j].intern()].push_back(i);
  }

  // configure the acceptance budget (heuristic only).
  m_costMetric = opt.costMetric.get();
  m_gateSubsumption = opt.gateSubsumption.get();
  m_maxResolventLen = opt.bveMaxResolventLen.get();
  double budget = opt.growthBudget.get();
  if (budget < 0) budget = 0;
  m_clauseBudget = (unsigned)(budget * (double)limitNbClauses);
  m_litBudget = (long long)(budget * (double)initLits);
  m_nbLits = initLits;

  // configure the fill-based elimination guard (heuristic only, opt-in).  The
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

  // ----- worklist of gates whose output is a DAC leaf (parentCounter == 0).
  // Lazy min-heap keyed by (input size, #occurrences of the output): smaller,
  // cheaper-to-substitute gates first.  Stale entries (RM / no longer a leaf)
  // are filtered on pop.
  using GKey = std::pair<unsigned, unsigned>;
  using HeapEntry = std::pair<GKey, unsigned>;
  std::priority_queue<HeapEntry, std::vector<HeapEntry>, std::greater<>> heap;

  auto gateReady = [&](unsigned gi) {
    Gate& g = dac[gi];
    return g.type != RM && parentCounter[g.output.var()] == 0;
  };
  auto pushGate = [&](unsigned gi) {
    if (!gateReady(gi)) return;
    Lit o = dac[gi].output;
    unsigned occ =
        occClauses[o.intern()].size() + occClauses[(~o).intern()].size();
    heap.push({GKey{(unsigned)dac[gi].input.size(), occ}, gi});
  };
  auto flushNewlyReady = [&]() {
    for (Var v : m_newlyReady)
      for (unsigned gi : gatesByOutputVar[v]) pushGate(gi);
    m_newlyReady.clear();
  };

  for (unsigned i = 0; i < dac.size(); i++) pushGate(i);

  std::vector<unsigned> rejected;
  while (!timer.isTimeout()) {
    // 1. drain pending unit literals first.
    if (units.size()) {
      bool problemIsUNSAT = !removeUnit(units, clauses, occClauses, freePlace,
                                        dac, occDac, parentCounter, eliminated);
      if (problemIsUNSAT) {
        if (verbose) std::cout << "c [ELIMINATOR] IS UNSAT BY PREPROC\n";
        clauses.clear();
        clauses.push_back({Lit::makeLitTrue(1)});
        clauses.push_back({Lit::makeLitFalse(1)});
        return;
      }
      assert(!units.size());
      flushNewlyReady();
      // The formula shrank: previously-rejected gates may now fit.
      for (unsigned r : rejected) pushGate(r);
      rejected.clear();
      continue;
    }

    // 2. pick the cheapest ready gate.
    if (heap.empty()) break;
    unsigned gi = heap.top().second;
    heap.pop();
    if (!gateReady(gi)) continue;

    Gate& g = dac[gi];
    if (!canBeUsed(g, clauses, freePlace, occClauses)) {
      rejected.push_back(gi);
      continue;
    }

    // 3. eliminate the variable through the gate.
    m_newClauses.clear();
    switch (g.type) {
      case EQUIV:
        eliminateOneEquiv(units, clauses, occClauses, freePlace, g, gi, occDac,
                          parentCounter, eliminated);
        break;
      case OR:
        eliminateOneOr(units, clauses, occClauses, freePlace, g, gi, occDac,
                       parentCounter, eliminated);
        break;
      case XOR:
        eliminateOneXor(units, clauses, occClauses, freePlace, g, gi, occDac,
                        parentCounter, eliminated);
        break;
      default:
        continue;
    }
    m_nbLits += m_lastDeltaLits;
    if (m_limitElimFill) updatePrimalGraph(m_newClauses, clauses);

    // Invalidate every *other* gate that defines the same (now eliminated)
    // output var, detaching it from the DAC so later unit propagation never
    // trips on it (the chosen gate gi was already detached above).
    for (unsigned sib : gatesByOutputVar[g.output.var()]) {
      if (sib == gi) continue;
      Gate& h = dac[sib];
      if (h.type == RM) continue;
      removeOcc<unsigned>(occDac[h.output.intern()], sib);
      for (auto& l : h.input) {
        removeOcc<unsigned>(occDac[l.intern()], sib);
        decParent(parentCounter, l.var());
      }
      h.type = RM;
    }

    // 4. simplify the freshly created clauses.
    if (m_gateSubsumption && m_newClauses.size())
      backwardSubsumeAndStrengthen(m_newClauses, clauses, occClauses, freePlace,
                                   units);
    m_newClauses.clear();

    flushNewlyReady();
    for (unsigned r : rejected) pushGate(r);
    rejected.clear();
  }

  if (verbose)
    std::cout << "c [ELIMINATOR] Eliminated variables: " << eliminated.size()
              << "\n";
}  // eliminate

/**
 * @brief EliminatorGates::removeUnit implementation.
 */
bool EliminatorGates::removeUnit(std::vector<Lit>& units,
                                 std::vector<std::vector<Lit>>& clauses,
                                 std::vector<std::vector<unsigned>>& occClauses,
                                 std::vector<unsigned>& freePlace,
                                 std::vector<Gate>& dac,
                                 std::vector<std::vector<unsigned>>& occDac,
                                 std::vector<unsigned>& parentCounter,
                                 std::vector<Lit>& eliminated) {
  while (units.size()) {
    Lit l = units.back();
    if (!m_isUnit[l.var()]) eliminated.push_back(l);
    m_isUnit[l.var()] = true;
    units.pop_back();

    // consider the positive side for the clauses.
    for (auto& idx : occClauses[l.intern()]) {
      std::vector<Lit>& cl = clauses[idx];
      freePlace.push_back(idx);

      // remove idx from the other literal in cl.
      for (auto& m : cl)
        if (m != l) removeOcc<unsigned>(occClauses[m.intern()], idx);
      cl.clear();
    }
    occClauses[l.intern()].clear();

    // consider the negative side for the clauses.
    for (auto& idx : occClauses[(~l).intern()]) {
      removeOcc<Lit>(clauses[idx], ~l);
      if (clauses[idx].size() == 1) units.push_back(clauses[idx][0]);
      if (clauses[idx].size() == 0) return false;
    }
    occClauses[(~l).intern()].clear();

    // consider the positive side for the DAC
    for (auto& idx : occDac[l.intern()]) {
      Gate& g = dac[idx];
      assert(g.type != RM);

      if (l == g.output) {
        // propagate if g is an AND gate.
        if (g.type == AND || g.type == EQUIV)
          for (auto& m : g.input) units.push_back(m);

        // remove the gate.
        g.type = RM;
        for (auto& m : g.input) {
          decParent(parentCounter, m.var());
          removeOcc<unsigned>(occDac[m.intern()], idx);
        }
      } else {
        switch (g.type) {
          case OR:
            units.push_back(g.output);
            g.type = RM;
            removeOcc<unsigned>(occDac[g.output.intern()], idx);
            for (auto& m : g.input) {
              if (m != l) {
                removeOcc<unsigned>(occDac[m.intern()], idx);
                decParent(parentCounter, m.var());
              }
            }
            break;
          case AND:
            removeOcc<Lit>(g.input, l);
            if (g.input.size() == 1) g.type = EQUIV;
            break;
          case XOR:
            removeOcc<Lit>(g.input, l);
            removeOcc<unsigned>(occDac[g.output.intern()], idx);
            g.output = ~g.output;
            occDac[g.output.intern()].push_back(idx);
            if (g.input.size() == 1) g.type = EQUIV;
            break;
          case EQUIV:
            units.push_back(g.output);
            removeOcc<unsigned>(occDac[g.output.intern()], idx);
            g.type = RM;
            break;
          default:
            assert(0);  // cannot be there.
            break;
        }
        decParent(parentCounter, l.var());
      }
    }
    occDac[l.intern()].clear();

    // consider the negative side for the DAC
    for (auto& idx : occDac[(~l).intern()]) {
      Gate& g = dac[idx];
      assert(g.type != RM);

      if (~l == g.output) {
        // propagate if g is an AND gate.
        if (g.type == OR || g.type == EQUIV)
          for (auto& m : g.input) units.push_back(~m);

        // remove the gate.
        g.type = RM;
        for (auto& m : g.input) {
          decParent(parentCounter, m.var());
          removeOcc<unsigned>(occDac[m.intern()], idx);
        }
      } else {
        switch (g.type) {
          case AND:
            units.push_back(~g.output);
            g.type = RM;
            removeOcc<unsigned>(occDac[g.output.intern()], idx);
            for (auto& m : g.input) {
              if (m != l) {
                removeOcc<unsigned>(occDac[m.intern()], idx);
                decParent(parentCounter, m.var());
              }
            }
            break;
          case OR:
            removeOcc<Lit>(g.input, ~l);
            if (g.input.size() == 1) g.type = EQUIV;
            break;
          case XOR:
            removeOcc<Lit>(g.input, ~l);
            if (g.input.size() == 1) g.type = EQUIV;
            break;
          case EQUIV:
            units.push_back(~g.output);
            removeOcc<unsigned>(occDac[g.output.intern()], idx);
            g.type = RM;
            break;
          default:
            assert(0);  // cannot be there.
            break;
        }
        decParent(parentCounter, l.var());
      }
    }
    occDac[(~l).intern()].clear();
  }

  return true;
}  // removeUnit

/**
 * @brief EliminatorGates::eliminateOneEquiv implementation.
 */
void EliminatorGates::eliminateOneEquiv(
    std::vector<Lit>& units, std::vector<std::vector<Lit>>& clauses,
    std::vector<std::vector<unsigned>>& occClauses,
    std::vector<unsigned>& freePlace, Gate& g, unsigned idxGate,
    std::vector<std::vector<unsigned>>& occDac,
    std::vector<unsigned>& parentCounter, std::vector<Lit>& eliminated) {
  removeOcc<unsigned>(occDac[g.output.intern()], idxGate);
  removeOcc<unsigned>(occDac[g.input[0].intern()], idxGate);

  assert(g.input.size() == 1);
  Lit l1 = g.output, l2 = g.input[0];
  for (unsigned cpt = 0; cpt < 2; cpt++) {
    l1 = ~l1;
    l2 = ~l2;

    for (auto& idx : occClauses[l1.intern()]) {
      std::vector<Lit>& cl = clauses[idx];

      unsigned pos = 0;
      bool taut = false, presentL2 = false;
      for (unsigned i = 0; !taut && i < cl.size(); i++) {
        if (cl[i] == l1)
          pos = i;
        else if (cl[i] == l2) {
          presentL2 = true;
        } else if (cl[i] == ~l2)
          taut = true;
      }

      if (presentL2) {
        cl[pos] = cl.back();
        cl.pop_back();

        // If cl shrank to a unit, keep it in place: occClauses[cl[0]] still
        // references idx, so removeUnit will reclaim the slot consistently.
        if (cl.size() == 1) units.push_back(cl[0]);

        continue;
      } else if (taut) {
        for (auto& l : cl)
          if (l != l1) removeOcc<unsigned>(occClauses[l.intern()], idx);
        cl.clear();
        freePlace.push_back(idx);
      } else {
        cl[pos] = l2;
        occClauses[l2.intern()].push_back(idx);
      }
    }
    occClauses[l1.intern()].clear();
  }

  eliminated.push_back(l1);
  g.type = RM;
  decParent(parentCounter, l2.var());
}  // eliminateOneEquiv

/**
 * @brief EliminatorGates::eliminateOneOr implementation.
 */
void EliminatorGates::eliminateOneOr(
    std::vector<Lit>& units, std::vector<std::vector<Lit>>& clauses,
    std::vector<std::vector<unsigned>>& occClauses,
    std::vector<unsigned>& freePlace, Gate& g, unsigned idxGate,
    std::vector<std::vector<unsigned>>& occDac,
    std::vector<unsigned>& parentCounter, std::vector<Lit>& eliminated) {
  removeOcc<unsigned>(occDac[g.output.intern()], idxGate);
  for (auto& l : g.input) removeOcc<unsigned>(occDac[l.intern()], idxGate);

  eliminated.push_back(g.output);
  g.type = RM;

  // reduce the parent counter.
  for (auto& l : g.input) decParent(parentCounter, l.var());

  // extend the clause with output definition.
  for (auto& idx : occClauses[g.output.intern()]) {
    // we want to dead with the real clause.
    std::vector<Lit>& cl = clauses[idx];

    // mark the literal and remove the output.
    unsigned j = 0;
    for (unsigned i = 0; i < cl.size(); i++)
      if (cl[i] != g.output) {
        m_marked[cl[i].intern()] = 1;
        cl[j++] = cl[i];
      }
    cl.resize(j);

    bool isTaut = false;
    for (auto& m : g.input)
      if (m_marked[(~m).intern()]) {
        isTaut = true;
        break;
      }

    if (!isTaut) {
      for (auto& m : g.input)
        if (!m_marked[m.intern()]) {
          cl.push_back(m);
          occClauses[m.intern()].push_back(idx);
        }
    }
    for (auto& l : cl) m_marked[l.intern()] = 0;

    if (isTaut) {
      for (auto& l : cl)
        if (l != g.output) removeOcc<unsigned>(occClauses[l.intern()], idx);
      cl.clear();
      freePlace.push_back(idx);
    } else
      m_newClauses.push_back(idx);
  }
  occClauses[g.output.intern()].clear();

  // extend the clause with negation output definition.
  for (auto& idx : occClauses[(~g.output).intern()]) {
    assert(idx < clauses.size());
    // we need a copy
    std::vector<Lit> cl = clauses[idx];

    // remove the output and mark the literal.
    unsigned j = 0;
    for (unsigned i = 0; i < cl.size(); i++)
      if (cl[i] != ~g.output) {
        m_marked[cl[i].intern()] = 1;
        cl[j++] = cl[i];
      }
    cl.resize(j);

    std::vector<Lit> relevantLit;
    bool selfSubsum = false;
    for (auto& m : g.input) {
      if (!m_marked[m.intern()]) relevantLit.push_back(~m);
      if (m_marked[(~m).intern()]) selfSubsum = true;
    }

    // unmark.
    for (auto& l : cl) m_marked[l.intern()] = 0;

    if (selfSubsum) {
      if (cl.size() > 1) {
        clauses[idx] = cl;
        m_newClauses.push_back(idx);
      } else {
        // Strengthened to the unit cl[0] (not clauses[idx][0], which may be
        // ~g.output).  Keep it in place: occClauses[cl[0]] still references
        // idx, so removeUnit will reclaim the slot consistently.
        clauses[idx] = cl;
        units.push_back(cl[0]);
      }
    } else {
      if (!relevantLit.size()) {
        // remove the clause
        for (auto& l : cl) removeOcc<unsigned>(occClauses[l.intern()], idx);
        clauses[idx].clear();
        freePlace.push_back(idx);
      } else {
        while (relevantLit.size() > 1) {
          Lit addedLit = relevantLit.back();
          relevantLit.pop_back();

          // create clauses
          unsigned pos = clauses.size();
          if (freePlace.size()) {
            pos = freePlace.back();
            freePlace.pop_back();
            clauses[pos] = cl;
          } else
            clauses.push_back(cl);

          clauses[pos].push_back(addedLit);
          for (auto& m : clauses[pos]) {
            assert(m.intern() < occClauses.size());
            occClauses[m.intern()].push_back(pos);
          }
          m_newClauses.push_back(pos);
        }

        clauses[idx] = cl;
        clauses[idx].push_back(relevantLit[0]);
        occClauses[relevantLit[0].intern()].push_back(idx);
        m_newClauses.push_back(idx);
      }
    }
  }

  occClauses[(~g.output).intern()].clear();
}  // eliminateOneOr

/**
 * @brief EliminatorGates::eliminateOneXor implementation.
 */
void EliminatorGates::eliminateOneXor(
    std::vector<Lit>& units, std::vector<std::vector<Lit>>& clauses,
    std::vector<std::vector<unsigned>>& occClauses,
    std::vector<unsigned>& freePlace, Gate& g, unsigned idxGate,
    std::vector<std::vector<unsigned>>& occDac,
    std::vector<unsigned>& parentCounter, std::vector<Lit>& eliminated) {
  // detach the gate from the DAC occurrence structure (kept consistent with the
  // OR/EQUIV paths so that later unit propagation never trips on a stale gate).
  removeOcc<unsigned>(occDac[g.output.intern()], idxGate);
  for (auto& l : g.input) {
    removeOcc<unsigned>(occDac[l.intern()], idxGate);
    decParent(parentCounter, l.var());
  }

  // eliminate the variable with the XOR gate.
  g.type = RM;

  // generate the xor clauses.
  unsigned nbClause = 0;
  for (unsigned x = 0; x < ((unsigned)1 << g.input.size()); x++) {
    assert(((unsigned)1 << g.input.size()) < (1 << LIMIT_XOR_SIZE));
    if (m_lookupTable[x] & 1) continue;

    // prepare the xor clause.
    for (unsigned i = 0; i < g.input.size(); i++)
      m_memory_xor[nbClause][i] = g.input[i];

    // flip the sign of positive bits.
    Lit* ptr = m_memory_xor[nbClause];
    unsigned tmp = x;
    while (tmp) {
      if (tmp & 1) *ptr = ~(*ptr);
      ptr++;
      tmp >>= 1;
    }

    nbClause++;
  }

  // replace.
  for (unsigned ite = 0; ite < 2; ite++) {
    Lit l = !ite ? g.output : ~g.output;

    for (auto idx : occClauses[l.intern()]) {
      std::vector<Lit>& cl = clauses[idx];

      // remove l and mark the literal of cl.
      int pos = -1;
      for (unsigned i = 0; i < cl.size(); i++)
        if (cl[i] != l)
          m_marked[cl[i].intern()] = 1;
        else
          pos = (int)i;
      assert(pos != -1);

      // remove the l.
      cl[pos] = cl.back();
      cl.pop_back();

      // generate the additional needed clauses.
      for (unsigned i = 0; i < nbClause; i++) {
        // check if when combining with the current clause we get top.
        bool taut = false;
        if (ite) m_memory_xor[i][0] = ~m_memory_xor[i][0];
        for (unsigned j = 0; !taut && j < g.input.size(); j++) {
          assert(m_memory_xor[i][j].intern() < m_marked.size());
          if ((taut = m_marked[(~m_memory_xor[i][j]).intern()])) break;
        }

        if (!taut) {
          // get a room for a new clause.
          unsigned pos = clauses.size();
          if (freePlace.size()) {
            pos = freePlace.back();
            freePlace.pop_back();
          } else
            clauses.push_back(std::vector<Lit>());

          // create the clause and add the occurrences.
          assert(pos < clauses.size());
          std::vector<Lit>& createdCl = clauses[pos];
          assert(createdCl.size() == 0);
          for (auto& l : clauses[idx]) createdCl.push_back(l);

          for (unsigned j = 0; j < g.input.size(); j++)
            if (!m_marked[m_memory_xor[i][j].intern()])
              createdCl.push_back(m_memory_xor[i][j]);

          for (auto& l : createdCl) occClauses[l.intern()].push_back(pos);
          m_newClauses.push_back(pos);
        }

        if (ite) m_memory_xor[i][0] = ~m_memory_xor[i][0];
      }

      for (auto l : clauses[idx]) {
        m_marked[l.intern()] = 0;
        removeOcc<unsigned>(occClauses[l.intern()], idx);
      }
      clauses[idx].clear();
      freePlace.push_back(idx);
    }

    occClauses[l.intern()].clear();
  }

  eliminated.push_back(g.output);
}  // eliminateOneXor

/**
 * @brief EliminatorGates::backwardSubsumeAndStrengthen implementation.
 */
void EliminatorGates::backwardSubsumeAndStrengthen(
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

    // Pivot: literal in R with the fewest occurrences.
    Lit pivot = R[0];
    for (unsigned i = 1; i < R.size(); i++)
      if (occClauses[R[i].intern()].size() < occClauses[pivot.intern()].size())
        pivot = R[i];

    // Copy to avoid iterator invalidation while we mutate occurrence lists.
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
        for (const Lit& m : D)
          removeOcc<unsigned>(occClauses[m.intern()], posD);
        D.clear();
        freePlace.push_back(posD);
      } else {
        // Strengthen D by removing strengthenLit.
        removeOcc<unsigned>(occClauses[strengthenLit.intern()], posD);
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
 * @brief EliminatorGates::canBeUsed implementation.
 *
 * Estimates the net change in clauses / literals caused by substituting the
 * gate, then accepts only if it keeps the formula within the configured budget.
 * The estimate ignores the subsequent subsumption pass, so it is a conservative
 * upper bound on the growth.  Acceptance never affects correctness -- only
 * which (and how many) variables get eliminated.
 */
bool EliminatorGates::canBeUsed(
    Gate& g, std::vector<std::vector<Lit>>& clauses,
    std::vector<unsigned>& freePlace,
    std::vector<std::vector<unsigned>>& occClauses) {
  m_lastDeltaLits = 0;

  if (g.type == EQUIV) return true;  // substitution, never grows the formula.

  long long activeClauses =
      (long long)clauses.size() - (long long)freePlace.size();
  long long deltaClauses = 0, deltaLits = 0;
  long long maxNewLen = 0;  // longest clause this substitution would create

  auto withinBudget = [&]() {
    if (m_costMetric == COST_CLAUSES)
      return activeClauses + deltaClauses <= (long long)m_clauseBudget;
    return m_nbLits + deltaLits <= m_litBudget;
  };

  switch (g.type) {
    case OR: {
      Lit o = g.output;
      const unsigned k = g.input.size();
      for (auto& l : g.input) m_markedCanBeUsed[l.intern()] = true;

      // Positive side: each clause keeps its slot (substitute the OR body).
      for (auto& idx : occClauses[o.intern()]) {
        std::vector<Lit>& cl = clauses[idx];
        unsigned presentInputs = 0;
        bool isTaut = false;
        for (auto& l : cl) {
          if (l == o) continue;
          if (m_markedCanBeUsed[(~l).intern()]) {
            isTaut = true;
            break;
          }
          if (m_markedCanBeUsed[l.intern()]) presentInputs++;
        }
        if (isTaut) {
          deltaClauses -= 1;
          deltaLits -= (long long)cl.size();
        } else {
          deltaLits +=
              (long long)(k - presentInputs) - 1;  // add inputs, drop o
          long long nl = (long long)cl.size() - 1 + (long long)(k - presentInputs);
          if (nl > maxNewLen) maxNewLen = nl;
        }
      }

      // Negative side: resolve each clause against the (o ∨ ~in_j) clauses.
      // Each negative resolvent has size ~ |cl| (drop ~o, add one ~in).
      for (auto& idx : occClauses[(~o).intern()]) {
        std::vector<Lit>& cl = clauses[idx];
        for (auto& m : cl) m_marked[m.intern()] = 1;

        unsigned r = 0;
        bool selfSubsum = false;
        for (auto& in : g.input) {
          if (m_marked[(~in).intern()]) selfSubsum = true;
          if (!m_marked[in.intern()]) r++;
        }
        for (auto& m : cl) m_marked[m.intern()] = 0;

        long long sz = (long long)cl.size();  // includes ~o
        if (selfSubsum) {
          deltaLits -= 1;  // strengthened: drop ~o
        } else if (r == 0) {
          deltaClauses -= 1;
          deltaLits -= sz;
        } else {
          deltaClauses += (long long)r - 1;
          deltaLits += ((long long)r - 1) * sz;
          if (sz > maxNewLen) maxNewLen = sz;
        }
      }

      for (auto& l : g.input) m_markedCanBeUsed[l.intern()] = false;
      m_lastDeltaLits = deltaLits;
      if (m_maxResolventLen > 0 && maxNewLen > (long long)m_maxResolventLen)
        return false;
      if (!withinBudget()) return false;
      return !m_limitElimFill || respectsFillGuard(g.output.var());
    }

    case XOR: {
      const unsigned k = g.input.size();
      if (k >= LIMIT_XOR_SIZE) return false;  // keep m_memory_xor in bounds.

      long long nbHalf = (long long)1 << (k - 1);  // parity clauses per side
      long long P = (long long)occClauses[g.output.intern()].size();
      long long N = (long long)occClauses[(~g.output).intern()].size();
      long long touched = P + N;

      long long sumSizes = 0, maxC = 0;
      for (auto& idx : occClauses[g.output.intern()]) {
        long long s = (long long)clauses[idx].size();
        sumSizes += s;
        if (s > maxC) maxC = s;
      }
      for (auto& idx : occClauses[(~g.output).intern()]) {
        long long s = (long long)clauses[idx].size();
        sumSizes += s;
        if (s > maxC) maxC = s;
      }

      // each touched clause spawns up to nbHalf clauses of size (|C|-1+k).
      deltaClauses = nbHalf * touched - touched;
      deltaLits = nbHalf * (sumSizes + (long long)(k - 1) * touched) - sumSizes;
      maxNewLen = maxC - 1 + (long long)k;

      m_lastDeltaLits = deltaLits;
      if (m_maxResolventLen > 0 && maxNewLen > (long long)m_maxResolventLen)
        return false;
      if (!withinBudget()) return false;
      return !m_limitElimFill || respectsFillGuard(g.output.var());
    }

    default:
      return false;
  }

  return false;
}  // canBeUsed

/**
 * @brief EliminatorGates::buildPrimalGraph implementation.
 */
void EliminatorGates::buildPrimalGraph(
    unsigned nbVar, const std::vector<std::vector<Lit>>& clauses) {
  m_primalNeighbors.assign(nbVar + 1, std::vector<Var>());
  for (auto& cl : clauses)
    for (unsigned i = 0; i < cl.size(); i++)
      for (unsigned j = i + 1; j < cl.size(); j++)
        insertPrimalEdge(cl[i].var(), cl[j].var());
}  // buildPrimalGraph

/**
 * @brief EliminatorGates::insertPrimalEdge implementation.
 */
bool EliminatorGates::insertPrimalEdge(Var u, Var v) {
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
 * @brief EliminatorGates::updatePrimalGraph implementation.
 */
void EliminatorGates::updatePrimalGraph(
    const std::vector<unsigned>& newClauseIdxs,
    const std::vector<std::vector<Lit>>& clauses) {
  for (unsigned idx : newClauseIdxs) {
    const std::vector<Lit>& cl = clauses[idx];
    for (unsigned i = 0; i < cl.size(); i++)
      for (unsigned j = i + 1; j < cl.size(); j++)
        insertPrimalEdge(cl[i].var(), cl[j].var());
  }
}  // updatePrimalGraph

/**
 * @brief EliminatorGates::respectsFillGuard implementation.
 *
 * Accept substituting a gate with output v if its fill-in (new edges among v's
 * neighbours) is within m_effectiveMaxFill.  A degree-d variable can add at
 * most d(d-1)/2 edges, so when that bound already fits the tolerance the
 * fill-in need not be computed.
 */
bool EliminatorGates::respectsFillGuard(Var v) {
  const size_t d = m_primalNeighbors[v].size();
  const long long maxEdges = (long long)d * (long long)(d - 1) / 2;
  if (maxEdges <= m_effectiveMaxFill) return true;
  return eliminationFillIn(m_primalNeighbors, v, m_fillMark) <= m_effectiveMaxFill;
}  // respectsFillGuard

}  // namespace eliminator
}  // namespace bipe
