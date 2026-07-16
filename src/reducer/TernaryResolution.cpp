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
#include "TernaryResolution.hpp"

#include <algorithm>
#include <set>

namespace bipe {
namespace reducer {

/**
 * @brief TernaryResolution::run implementation.
 *
 * Single sweep: for every variable, resolve each pair of short (length<=3)
 * clauses of opposite polarity and append the resolvent when it is non-taut,
 * non-empty and of length<=3, deduplicated against the existing short clauses
 * and the resolvents already added.  Newly added resolvents are NOT fed back
 * into the occurrence lists during the sweep, which bounds the work and avoids
 * cascades; the iterated eliminate/reduce loop re-runs the pass as needed.
 */
void TernaryResolution::run(unsigned nbVar,
                            std::vector<std::vector<Lit>>& clauses,
                            long long maxSteps, bool verbose,
                            const Timer& timer) {
  const unsigned nbLit = 2 * (nbVar + 1);

  // Occurrence lists over the SHORT clauses only (length 1..3): only these can
  // produce a resolvent of length <= 3.
  std::vector<std::vector<unsigned>> occ(nbLit);
  std::set<std::vector<unsigned>> seen;  // canonical keys of short clauses

  auto keyOf = [](const std::vector<Lit>& c) {
    std::vector<unsigned> k;
    k.reserve(c.size());
    for (Lit l : c) k.push_back(l.intern());
    std::sort(k.begin(), k.end());
    k.erase(std::unique(k.begin(), k.end()), k.end());
    return k;
  };

  for (unsigned i = 0; i < clauses.size(); i++) {
    const std::vector<Lit>& c = clauses[i];
    if (c.size() == 0 || c.size() > 3) continue;
    for (Lit l : c) occ[l.intern()].push_back(i);
    seen.insert(keyOf(c));
  }

  // Cap how much the pass may grow the formula (avoid bloating treewidth): at
  // most double the current clause count.
  const unsigned addedCap = (unsigned)clauses.size();
  std::vector<signed char> mark(nbLit, 0);
  std::vector<Lit> resolvent;
  long long steps = 0;
  bool stop = false;

  for (unsigned v = 1; v <= nbVar && m_nbAdded < addedCap && !stop; v++) {
    if ((v & 0x3ff) == 0 && timer.isTimeout()) break;
    Lit pos = Lit::makeLitTrue(v);
    Lit neg = Lit::makeLitFalse(v);
    const std::vector<unsigned>& occPos = occ[pos.intern()];
    const std::vector<unsigned>& occNeg = occ[neg.intern()];
    if (occPos.empty() || occNeg.empty()) continue;

    for (unsigned ip = 0; ip < occPos.size() && m_nbAdded < addedCap && !stop;
         ip++) {
      // Copy the positive parent's literals (excluding the pivot) into the
      // resolvent buffer and mark them.  We must not hold a reference into
      // `clauses` here: appending resolvents below may reallocate it.
      resolvent.clear();
      {
        const std::vector<Lit>& clP = clauses[occPos[ip]];
        for (Lit m : clP)
          if (m != pos) {
            mark[m.intern()] = 1;
            resolvent.push_back(m);
          }
      }
      const unsigned base = (unsigned)resolvent.size();  // clP\{pos} portion

      for (unsigned in = 0; in < occNeg.size() && m_nbAdded < addedCap; in++) {
        if (maxSteps > 0 && ++steps > maxSteps) {
          stop = true;
          break;
        }

        // Merge clN\{neg} into the resolvent; detect tautology.
        bool taut = false;
        {
          const std::vector<Lit>& clN = clauses[occNeg[in]];
          for (Lit m : clN) {
            if (m == neg) continue;
            if (mark[(~m).intern()]) {
              taut = true;
              break;
            }
            if (!mark[m.intern()]) {  // not already in resolvent
              mark[m.intern()] = 1;
              resolvent.push_back(m);
            }
          }
        }

        if (!taut && resolvent.size() >= 1 && resolvent.size() <= 3) {
          std::vector<unsigned> k = keyOf(resolvent);
          if (seen.insert(k).second) {
            clauses.push_back(resolvent);  // copy (entailed -> count-preserving)
            m_nbAdded++;
          }
        }

        // Roll back the literals contributed by clN for the next partner.
        while (resolvent.size() > base) {
          mark[resolvent.back().intern()] = 0;
          resolvent.pop_back();
        }
      }

      // Unmark every literal still marked (base portion, plus any partial merge
      // left over when the step budget tripped mid-clause).
      for (Lit m : resolvent) mark[m.intern()] = 0;
    }
  }

  if (verbose)
    m_out << "c [TERNARY-RES] #clauses-added: " << m_nbAdded
          << " (steps: " << steps << ")\n";
}  // run

}  // namespace reducer
}  // namespace bipe
