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
#include "BoundedVariableAddition.hpp"

#include <algorithm>
#include <map>
#include <queue>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace bipe {
namespace eliminator {

namespace {

// ─── Faithful port of Arjun's Structured BVA (SBVA, Haberlandt, Green & Heule
//     2023; reference src/sbva.cpp) ────────────────────────────────────────────
//
// Works in DIMACS signed-int literal space (1..n, with sign), which is how the
// reference algorithm is written.  Arjun's Eigen sparse adjacency vectors are
// replaced by hash maps; everything else mirrors the reference: a priority queue
// of literals by occurrence, an lmin-based clause-matching that grows a maximal
// |L|x|R| grid per seed literal, the ThreeHop structural tie-break that keeps the
// factoring grid-like (lowering tree width), and the model-count-preserving
// auxiliary-variable definition.  The latter clause (⋀L ⇒ ¬f) makes the fresh
// variable f functionally defined (f ≡ ¬⋀L), hence a factor of 1 — so it can stay
// a *counted* variable for standard (non-projected) model counting.
struct Sbva {
  struct Cl {
    bool deleted = false;
    std::vector<int> lits;  // sorted
  };

  std::vector<Cl> clauses;
  std::vector<std::vector<int>> litToClauses;  // index = litIndex(l)
  std::vector<long long> litCountAdjust;       // index = litIndex(l)
  long long numVars = 0;

  // Lazy variable-level co-occurrence ("adjacency"): adj[varIdx] maps a
  // co-occurring varIdx -> count over every clause that mentions the variable.
  std::vector<std::unordered_map<int, long long>> adj;
  std::vector<char> adjReady;
  std::map<int, long long> heurCache;  // ThreeHop cache, cleared per seed

  long long steps = 0;
  long long maxSteps = 0;
  bool structured = true;
  size_t numReplacements = 0;
  size_t maxReplacements = 0;  // 0 = unlimited
  // Arjun's defaults: skip a factoring unless |L| > litsCutoff OR |R| > clsCutoff
  // — so SBVA spends a variable only on substantial, tree-width-cutting grids.
  size_t litsCutoff = 5;
  size_t clsCutoff = 4;

  static inline unsigned litIndex(int l) {
    return l > 0 ? (unsigned)(l * 2 - 2) : (unsigned)(-l * 2 - 1);
  }
  static inline int varIdx(int l) { return (l > 0 ? l : -l) - 1; }
  static inline long long reduction(long long lits, long long cls) {
    return lits * cls - (lits + cls);
  }
  inline long long realLitCount(int l) {
    return (long long)litToClauses[litIndex(l)].size() + litCountAdjust[litIndex(l)];
  }

  void ensureLitSpace(long long nv) {
    litToClauses.resize(nv * 2);
    litCountAdjust.resize(nv * 2, 0);
    adj.resize(nv);
    adjReady.resize(nv, 0);
  }

  // adj for the variable |l| (1-based), summed over clauses of both polarities.
  const std::unordered_map<int, long long>& adjacency(int v1) {
    int vi = v1 - 1;
    if (!adjReady[vi]) {
      auto& vec = adj[vi];
      vec.clear();
      for (int sign = 0; sign < 2; sign++) {
        int lit = sign ? -v1 : v1;
        for (int cid : litToClauses[litIndex(lit)]) {
          if (clauses[cid].deleted) continue;
          steps++;
          for (int v : clauses[cid].lits) vec[varIdx(v)] += 1;
        }
      }
      adjReady[vi] = 1;
    }
    return adj[vi];
  }

  // ThreeHop score: structural connectivity of l1 (seed) and l2 (candidate).
  long long threeHop(int l1, int l2) {
    auto it = heurCache.find(varIdx(l2));
    if (it != heurCache.end()) return it->second;
    const auto& v1 = adjacency(l1 > 0 ? l1 : -l1);
    const auto& v2 = adjacency(l2 > 0 ? l2 : -l2);
    long long total = 0;
    for (const auto& kv : v2) {
      steps++;
      const auto& vm = adjacency(kv.first + 1);  // intermediate variable
      long long dot = 0;
      const auto& sm = vm.size() < v1.size() ? vm : v1;
      const auto& bg = vm.size() < v1.size() ? v1 : vm;
      for (const auto& kw : sm) {
        auto f = bg.find(kw.first);
        if (f != bg.end()) dot += kw.second * f->second;
      }
      total += kv.second * dot;
    }
    heurCache[varIdx(l2)] = total;
    return total;
  }

  // diff := (a \ b), capped at maxDiff+1 entries (a, b sorted).
  static void clauseSub(const std::vector<int>& a, const std::vector<int>& b,
                        std::vector<int>& diff, unsigned maxDiff) {
    diff.clear();
    size_t ia = 0, ib = 0;
    while (ia < a.size() && ib < b.size() && diff.size() <= maxDiff) {
      if (a[ia] == b[ib]) {
        ia++;
        ib++;
      } else if (a[ia] < b[ib]) {
        diff.push_back(a[ia++]);
      } else {
        ib++;
      }
    }
    while (ia < a.size() && diff.size() <= maxDiff) diff.push_back(a[ia++]);
  }

  int leastFrequentNot(const std::vector<int>& lits, int var) {
    int lmin = 0;
    long long lminC = 0;
    for (int l : lits) {
      if (l == var) continue;
      long long c = realLitCount(l);
      if (lmin == 0 || c < lminC) {
        lmin = l;
        lminC = c;
      }
    }
    return lmin;
  }

  void run(const Timer& timer) {
    using P = std::pair<long long, int>;
    std::priority_queue<P> pq;
    for (long long i = 1; i <= numVars; i++) {
      pq.push({realLitCount((int)i), (int)i});
      pq.push({realLitCount(-(int)i), -(int)i});
    }

    std::vector<int> matchedLits, mClauses, mClausesSwap, mClausesId, mClausesIdSwap;
    std::vector<std::tuple<int, int>> clausesToRemove;     // (clauseIdx, id)
    std::vector<std::tuple<int, int, int>> matchedEntries;  // (lit, clauseIdx, idIn)
    std::vector<int> matchedEntriesLits;
    std::vector<int> diff;
    std::unordered_set<int> litsToUpdate;

    while (!pq.empty()) {
      if ((maxSteps > 0 && steps >= maxSteps) || timer.isTimeout()) break;
      if (maxReplacements != 0 && numReplacements >= maxReplacements) break;

      matchedLits.clear();
      mClauses.clear();
      mClausesId.clear();
      clausesToRemove.clear();
      heurCache.clear();

      P p = pq.top();
      pq.pop();
      int var = p.second;
      long long numMatched = p.first;
      if (numMatched == 0 || numMatched != realLitCount(var)) continue;

      matchedLits.push_back(var);
      for (size_t i = 0; i < litToClauses[litIndex(var)].size(); i++) {
        steps++;
        int ci = litToClauses[litIndex(var)][i];
        if (!clauses[ci].deleted) {
          mClauses.push_back(ci);
          mClausesId.push_back((int)i);
          clausesToRemove.push_back({ci, (int)i});
        }
      }

      while (true) {
        matchedEntries.clear();
        matchedEntriesLits.clear();

        for (size_t i = 0; i < mClauses.size(); i++) {
          steps++;
          Cl* clause = &clauses[mClauses[i]];
          int lmin = leastFrequentNot(clause->lits, var);
          if (lmin == 0) continue;
          for (int otherIdx : litToClauses[litIndex(lmin)]) {
            steps++;
            Cl* other = &clauses[otherIdx];
            if (other->deleted) continue;
            if (clause->lits.size() != other->lits.size()) continue;
            clauseSub(clause->lits, other->lits, diff, 2);
            if (diff.size() == 1 && diff[0] == var) {
              clauseSub(other->lits, clause->lits, diff, 2);
              int lit = diff[0];
              bool found = false;
              for (int l : matchedLits)
                if (l == lit) {
                  found = true;
                  break;
                }
              if (!found) {
                matchedEntries.push_back({lit, otherIdx, (int)i});
                matchedEntriesLits.push_back(lit);
              }
            }
          }
        }

        steps += matchedEntriesLits.size();
        std::sort(matchedEntriesLits.begin(), matchedEntriesLits.end());

        int lmax = 0;
        long long lmaxCount = 0;
        std::vector<int> ties;
        for (size_t i = 0; i < matchedEntriesLits.size();) {
          int lit = matchedEntriesLits[i];
          long long count = 0;
          while (i < matchedEntriesLits.size() && matchedEntriesLits[i] == lit) {
            count++;
            i++;
          }
          if (count > lmaxCount) {
            lmax = lit;
            lmaxCount = count;
            ties.clear();
            ties.push_back(lit);
          } else if (count == lmaxCount) {
            ties.push_back(lit);
          }
        }
        if (lmax == 0) break;

        long long curRed = reduction((long long)matchedLits.size(), (long long)mClauses.size());
        long long newRed = reduction((long long)matchedLits.size() + 1, lmaxCount);
        if (newRed <= curRed) break;

        if (structured && ties.size() > 1) {
          long long best = threeHop(var, ties[0]);
          for (size_t i = 1; i < ties.size(); i++) {
            steps++;
            long long h = threeHop(var, ties[i]);
            if (h > best) {
              best = h;
              lmax = ties[i];
            }
          }
        }

        matchedLits.push_back(lmax);
        mClausesSwap.assign(lmaxCount, 0);
        mClausesIdSwap.assign(lmaxCount, 0);
        int insert = 0;
        for (const auto& e : matchedEntries) {
          if (std::get<0>(e) != lmax) continue;
          int clauseIdx = std::get<1>(e);
          int idIn = std::get<2>(e);
          mClausesSwap[insert] = mClauses[idIn];
          mClausesIdSwap[insert] = mClausesId[idIn];
          insert++;
          clausesToRemove.push_back({clauseIdx, mClausesId[idIn]});
        }
        mClauses.swap(mClausesSwap);
        mClausesId.swap(mClausesIdSwap);
      }

      if (matchedLits.size() == 1) continue;
      // Arjun's size cutoff: apply only substantial grids.
      if (matchedLits.size() <= litsCutoff && mClauses.size() <= clsCutoff)
        continue;

      long long mClauseCount = (long long)mClauses.size();
      long long mLitCount = (long long)matchedLits.size();

      // ── Apply: introduce f, add the factored + definition clauses. ──
      numVars += 1;
      int f = (int)numVars;
      ensureLitSpace(numVars);

      // (lᵢ ∨ f)  for lᵢ ∈ L      → ¬f ⇒ ⋀L
      for (int i = 0; i < mLitCount; i++) {
        int lit = matchedLits[i];
        int nc = (int)clauses.size();
        Cl c;
        c.lits = {lit, f};
        std::sort(c.lits.begin(), c.lits.end());
        clauses.push_back(std::move(c));
        litToClauses[litIndex(lit)].push_back(nc);
        litToClauses[litIndex(f)].push_back(nc);
      }
      // (¬f ∨ restⱼ)  for each column → f ⇒ restⱼ
      for (int i = 0; i < mClauseCount; i++) {
        int clauseIdx = mClauses[i];
        int nc = (int)clauses.size();
        Cl c;
        c.lits.push_back(-f);
        for (int ml : clauses[clauseIdx].lits)
          if (ml != var) c.lits.push_back(ml);
        std::sort(c.lits.begin(), c.lits.end());
        for (int ml : c.lits)
          if (ml != -f) litToClauses[litIndex(ml)].push_back(nc);
        litToClauses[litIndex(-f)].push_back(nc);
        clauses.push_back(std::move(c));
      }
      // Model-count preservation: (¬f ∨ ⋁¬lᵢ) i.e. ⋀L ⇒ ¬f.  Makes f ≡ ¬⋀L
      // (functionally defined → factor 1), so f may be a counted variable.
      {
        int nc = (int)clauses.size();
        Cl c;
        c.lits.push_back(-f);
        for (int i = 0; i < mLitCount; i++) c.lits.push_back(-matchedLits[i]);
        std::sort(c.lits.begin(), c.lits.end());
        for (int ml : c.lits) litToClauses[litIndex(ml)].push_back(nc);
        clauses.push_back(std::move(c));
      }

      // Remove the grid clauses (those whose column id survived).
      std::set<int> validIds;
      for (int i = 0; i < mClauseCount; i++) validIds.insert(mClausesId[i]);
      litsToUpdate.clear();
      for (const auto& tr : clausesToRemove) {
        int clauseIdx = std::get<0>(tr);
        int id = std::get<1>(tr);
        if (validIds.find(id) == validIds.end()) continue;
        Cl* c = &clauses[clauseIdx];
        if (c->deleted) continue;
        c->deleted = true;
        for (int lit : c->lits) {
          litCountAdjust[litIndex(lit)] -= 1;
          litsToUpdate.insert(lit);
        }
      }

      for (int lit : litsToUpdate) {
        pq.push({realLitCount(lit), lit});
        int vi = varIdx(lit);
        adjReady[vi] = 0;
        adj[vi].clear();
      }
      pq.push({realLitCount(f), f});
      pq.push({realLitCount(-f), -f});
      pq.push({realLitCount(var), var});
      numReplacements++;
    }
  }
};

}  // namespace

BoundedVariableAddition::BoundedVariableAddition(std::ostream& out) : m_out(out) {}

void BoundedVariableAddition::run(Problem& problem, int maxRounds,
                                  unsigned maxNewVars, long long maxSteps,
                                  bool verbose, const Timer& timer,
                                  bool structured) {
  std::vector<std::vector<Lit>>& clauses = problem.getClauses();
  const unsigned origNbVar = problem.getNbVar();

  std::vector<Var>& projected = problem.getProjectedVar();
  const bool standardMC = projected.size() == origNbVar;

  // ── Import: split off units/empties (which SBVA never factors), clean and
  //    deduplicate the >=2-literal core into Arjun's int representation. ──
  std::vector<std::vector<Lit>> kept;  // units/empties, re-appended verbatim
  Sbva s;
  s.numVars = origNbVar;
  s.ensureLitSpace(origNbVar);
  s.maxSteps = maxSteps;
  s.structured = structured;
  s.maxReplacements = maxNewVars;
  (void)maxRounds;

  std::unordered_set<int> seen;  // literal dedup within a clause
  std::set<std::vector<int>> clauseSet;  // identical-clause dedup
  for (auto& C : clauses) {
    if (C.empty()) continue;
    if (C.size() <= 1) {
      kept.push_back(C);
      continue;
    }
    std::vector<int> lits;
    lits.reserve(C.size());
    seen.clear();
    bool taut = false;
    for (Lit l : C) {
      int h = l.human();
      if (seen.count(-h)) {
        taut = true;
        break;
      }
      if (seen.insert(h).second) lits.push_back(h);
    }
    if (taut) continue;
    if (lits.size() <= 1) {  // collapsed to a unit after dedup
      kept.push_back(C);
      continue;
    }
    std::sort(lits.begin(), lits.end());
    if (!clauseSet.insert(lits).second) continue;  // duplicate clause
    int idx = (int)s.clauses.size();
    Sbva::Cl c;
    c.lits = lits;
    s.clauses.push_back(std::move(c));
    for (int l : lits) s.litToClauses[Sbva::litIndex(l)].push_back(idx);
  }

  const size_t coreClausesIn = s.clauses.size();
  s.run(timer);

  // ── Export: rebuild bipe clauses from the surviving core + the kept units. ──
  auto toLit = [](int h) -> Lit {
    return h > 0 ? Lit::makeLitTrue((Var)h) : Lit::makeLitFalse((Var)(-h));
  };
  clauses.clear();
  size_t coreClausesOut = 0;
  for (auto& c : s.clauses) {
    if (c.deleted) continue;
    coreClausesOut++;
    std::vector<Lit> cl;
    cl.reserve(c.lits.size());
    for (int l : c.lits) cl.push_back(toLit(l));
    clauses.push_back(std::move(cl));
  }
  for (auto& C : kept) clauses.push_back(std::move(C));

  // New (functionally defined) variables: counted, but projected out of an
  // explicit "c p show" set when the instance was already projected.
  for (Var v = origNbVar + 1; v <= (Var)s.numVars; v++)
    if (standardMC) projected.push_back(v);

  problem.setNbVar((unsigned)s.numVars);
  m_nbAddedVars = (unsigned)(s.numVars - origNbVar);
  m_clausesRemoved = (long long)coreClausesIn - (long long)coreClausesOut;

  if (verbose)
    m_out << "c [BVA] added vars: " << m_nbAddedVars
          << " net clauses removed: " << m_clausesRemoved
          << (structured ? " (SBVA)" : " (plain)") << "\n";
}  // run

}  // namespace eliminator
}  // namespace bipe
