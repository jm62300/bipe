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
#include "Probing.hpp"

#include "src/utils/Propagator.hpp"

namespace bipe {
namespace eliminator {

/**
 * @brief Probing::Probing implementation.
 */
Probing::Probing(std::ostream& out) : m_out(out) {}

/**
 * @brief Probing::run implementation.
 */
void Probing::run(unsigned nbVar, std::vector<std::vector<Lit>>& clauses,
                  int maxRounds, bool verbose, const Timer& timer) {
  Propagator prop(nbVar, clauses, m_out, verbose);

  // Apply any already-present units first.
  prop.propagateLevelZero();
  if (prop.getIsUnsat()) {
    prop.extractFormula(clauses);
    return;
  }

  // Scratch marker for the common-implication (backbone) test.
  std::vector<bool> seen((nbVar + 1) << 1, false);
  std::vector<Lit> impliedPos, impliedNeg, forced;

  bool changed = true;
  for (int round = 0; changed && !prop.getIsUnsat() && !timer.isTimeout() &&
                      (maxRounds < 0 || round < maxRounds);
       round++) {
    changed = false;

    for (unsigned v = 1; v <= nbVar && !prop.getIsUnsat() && !timer.isTimeout();
         v++) {
      Lit pos = Lit::makeLitTrue(v);
      if (prop.value(pos) < l_Undef) continue;  // already assigned

      // Probe v = true.
      impliedPos.clear();
      if (!prop.decideAndComputeUnit(pos, impliedPos)) {
        // v = true conflicts → v = false is forced.
        prop.uncheckedEnqueue(~pos);
        prop.propagateLevelZero();
        m_nbFixed++;
        changed = true;
        continue;
      }

      // Probe v = false.
      impliedNeg.clear();
      if (!prop.decideAndComputeUnit(~pos, impliedNeg)) {
        // v = false conflicts → v = true is forced.
        prop.uncheckedEnqueue(pos);
        prop.propagateLevelZero();
        m_nbFixed++;
        changed = true;
        continue;
      }

      // Both polarities consistent: a literal implied by both is a backbone.
      forced.clear();
      for (const Lit& l : impliedPos) seen[l.intern()] = true;
      for (const Lit& l : impliedNeg)
        if (seen[l.intern()]) forced.push_back(l);
      for (const Lit& l : impliedPos) seen[l.intern()] = false;

      for (const Lit& l : forced) {
        if (prop.value(l) >= l_Undef) {  // not yet assigned
          prop.uncheckedEnqueue(l);
          m_nbFixed++;
          changed = true;
        }
      }
      if (changed) {
        prop.propagateLevelZero();
      }
    }

    if (verbose)
      m_out << "c [PROBING] round " << round << " #fixed: " << m_nbFixed
            << "\n";
  }

  // Emit the simplified formula (entailed units + clauses cleaned by the
  // level-zero assignment).
  prop.extractFormula(clauses);
}  // run

}  // namespace eliminator
}  // namespace bipe
