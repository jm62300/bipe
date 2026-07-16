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
#include "Subsumption.hpp"

namespace bipe {
namespace reducer {

/**
 * @brief Subsumption::Subsumption implementation.
 */
Subsumption::Subsumption(std::ostream& out) : m_out(out) {}

/**
 * @brief Subsumption::run implementation.
 *
 * Each round: (1) defensively clean clauses (drop duplicate literals, delete
 * tautologies), (2) build literal occurrence lists, (3) for every clause C use
 * its least-occurring literal as a pivot and scan the candidates in occ[pivot]
 * and occ[~pivot]:
 *   - C subsumes D (C ⊆ D)                      → delete D;
 *   - C self-subsumes D on one literal          → drop that literal from D.
 * Both are model-count preserving.  Repeats until a round makes no change.
 */
void Subsumption::run(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
                      int nbIteration, bool verbose, const Timer& timer) {
  const unsigned nLits = (nbVar + 1) << 1;
  // marked[l] == 1 if l ∈ C, == -1 if ~l ∈ C, else 0.  Kept all-zero between
  // clauses so it can be reused as scratch.
  std::vector<signed char> marked(nLits, 0);

  bool changed = true;
  for (int it = 0; changed && !timer.isTimeout() &&
                   (nbIteration < 0 || it < nbIteration);
       it++) {
    changed = false;

    // (1) Defensive cleanup: dedup literals, drop tautologies.
    for (auto& C : clauses) {
      if (C.empty()) continue;
      bool taut = false;
      unsigned w = 0;
      for (unsigned k = 0; k < C.size(); k++) {
        Lit l = C[k];
        if (marked[l.intern()] == 1) continue;          // duplicate literal
        if (marked[l.intern()] == -1) {                 // l and ~l present
          taut = true;
          break;
        }
        marked[l.intern()] = 1;
        marked[(~l).intern()] = -1;
        C[w++] = l;
      }
      // Unmark whatever we set (up to w written + possibly the offending one).
      for (unsigned k = 0; k < w; k++) {
        marked[C[k].intern()] = 0;
        marked[(~C[k]).intern()] = 0;
      }
      if (taut) {
        C.clear();
        m_nbRemoveClause++;
        changed = true;
      } else if (w != C.size()) {
        m_nbRemoveLit += (unsigned)(C.size() - w);  // duplicate literals dropped
        C.resize(w);
      }
    }

    // (2) Build occurrence lists over current clauses.
    std::vector<std::vector<unsigned>> occ(nLits);
    for (unsigned i = 0; i < clauses.size(); i++)
      for (const Lit& l : clauses[i]) occ[l.intern()].push_back(i);

    // (3) Subsumption + self-subsuming resolution.
    for (unsigned i = 0; i < clauses.size(); i++) {
      if (timer.isTimeout()) break;
      std::vector<Lit>& C = clauses[i];
      if (C.empty()) continue;

      // Mark C.
      for (const Lit& l : C) {
        marked[l.intern()] = 1;
        marked[(~l).intern()] = -1;
      }

      // Pivot: literal of C with the fewest occurrences.
      Lit pivot = C[0];
      for (unsigned k = 1; k < C.size(); k++)
        if (occ[C[k].intern()].size() < occ[pivot.intern()].size())
          pivot = C[k];

      const unsigned csize = (unsigned)C.size();

      // Candidate clauses: those containing pivot (subsumption + strengthening
      // on a non-pivot literal) or ~pivot (strengthening on pivot).
      for (int side = 0; side < 2; side++) {
        Lit scanLit = side == 0 ? pivot : ~pivot;
        // Copy the occurrence list: it may change as we edit clauses below.
        std::vector<unsigned> cand = occ[scanLit.intern()];
        for (unsigned posD : cand) {
          if (posD == i) continue;
          std::vector<Lit>& D = clauses[posD];
          if (D.empty() || D.size() < csize) continue;

          unsigned covered = 0;  // literals of C present in D
          unsigned opp = 0;      // literals of D whose negation is in C
          Lit oppLit = lit_Undef;
          bool unrelatedBreak = false;
          for (const Lit& m : D) {
            signed char mk = marked[m.intern()];
            if (mk == 1)
              covered++;
            else if (mk == -1) {
              opp++;
              oppLit = m;
              if (opp > 1) {  // cannot subsume or self-subsume
                unrelatedBreak = true;
                break;
              }
            }
          }
          if (unrelatedBreak) continue;

          if (opp == 0 && covered == csize) {
            // C ⊆ D : delete D.
            D.clear();
            m_nbRemoveClause++;
            changed = true;
          } else if (opp == 1 && covered == csize - 1 && D.size() > 1) {
            // Self-subsuming resolution: strengthen D by dropping oppLit.
            unsigned j = 0;
            while (j < D.size() && D[j] != oppLit) j++;
            if (j < D.size()) {
              D[j] = D.back();
              D.pop_back();
              m_nbRemoveLit++;
              changed = true;
            }
          }
        }
      }

      // Unmark C.
      for (const Lit& l : C) {
        marked[l.intern()] = 0;
        marked[(~l).intern()] = 0;
      }
    }

    if (verbose)
      m_out << "c [REDUCER SUBSUMPTION] #Iteration: " << it
            << " #cl-rm: " << m_nbRemoveClause
            << " #lit-rm: " << m_nbRemoveLit << "\n";
  }

  // Compact: drop the empty (subsumed / tautological) clause placeholders.
  // Strengthening is guarded to never reduce a clause below size 1, so no
  // size-0 clause here is the logical empty clause — all are safe to remove.
  unsigned w = 0;
  for (unsigned i = 0; i < clauses.size(); i++)
    if (!clauses[i].empty()) {
      if (i != w) clauses[w] = std::move(clauses[i]);
      w++;
    }
  clauses.resize(w);
}  // run

}  // namespace reducer
}  // namespace bipe
