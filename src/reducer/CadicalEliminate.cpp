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
#include "CadicalEliminate.hpp"

#include <cstdlib>

#include "3rdParty/cadical/src/cadical.hpp"

namespace bipe {
namespace reducer {

namespace {

/// Collects CaDiCaL's irredundant clauses back into bipe Lit clauses, recording
/// which variables still occur.
class ClauseCollector : public CaDiCaL::ClauseIterator {
 public:
  std::vector<std::vector<Lit>>& out;
  std::vector<bool>& appears;
  long long lits = 0;
  ClauseCollector(std::vector<std::vector<Lit>>& o, std::vector<bool>& a)
      : out(o), appears(a) {}
  bool clause(const std::vector<int>& cl) override {
    out.push_back({});
    out.back().reserve(cl.size());
    for (int d : cl) {
      out.back().push_back(Lit::makeLit(std::abs(d), d < 0));
      appears[std::abs(d)] = true;
    }
    lits += (long long)cl.size();
    return true;
  }
};

/// Binds CaDiCaL's terminate() poll to a bipe Timer.
class TimerTerm : public CaDiCaL::Terminator {
 public:
  const Timer* t;
  explicit TimerTerm(const Timer* tt) : t(tt) {}
  bool terminate() override { return t && t->isTimeout(); }
};

}  // namespace

bool CadicalEliminate::run(unsigned nbVar,
                           std::vector<std::vector<Lit>>& clauses,
                           const std::vector<bool>& isInput,
                           std::vector<Lit>& eliminated, int rounds,
                           int resolventLenLimit, int boundMax, bool verbose,
                           const Timer& timer) {
  m_nbElim = 0;
  if (timer.isTimeout() || clauses.empty()) return true;

  const size_t clausesBefore = clauses.size();

  CaDiCaL::Solver solver;

  // Variable elimination ON (the point of this pass) + its gate-substitution
  // variants; keep CaDiCaL's model-set-preserving inprocessing.
  solver.set("elim", 1);
  solver.set("elimsubst", 1);
  solver.set("vivify", 1);
  solver.set("subsume", 1);
  solver.set("probe", 1);
  solver.set("transred", 1);
  solver.set("inprocessing", 1);
  if (resolventLenLimit > 0) solver.set("elimclslim", resolventLenLimit);
  if (boundMax >= 0) solver.set("elimboundmax", boundMax);

  // Disable passes that are NOT count-preserving (remove blocked clauses or
  // substitute/merge variables in ways the projected count does not allow).
  solver.set("block", 0);
  solver.set("cover", 0);
  solver.set("decompose", 0);
  solver.set("congruence", 0);
  solver.set("instantiate", 0);
  solver.set("condition", 0);
  solver.set("factor", 0);
  solver.set("sweep", 0);

  TimerTerm term(&timer);
  solver.connect_terminator(&term);
  solver.resize((int)nbVar);

  for (const auto& cl : clauses) {
    for (const Lit& l : cl) solver.add(l.human());
    solver.add(0);
  }

  // Freeze the input set so CaDiCaL eliminates only the (defined) output vars.
  for (unsigned v = 1; v <= nbVar; v++)
    if (v < isInput.size() && isInput[v]) solver.freeze((int)v);

  const int res = solver.simplify(rounds);
  solver.disconnect_terminator();

  if (res == 20) {  // proven UNSAT
    clauses.assign(1, std::vector<Lit>());
    solver.disconnect_terminator();
    if (verbose) m_out << "c [CADICAL-ELIM] formula proven UNSAT\n";
    return false;
  }

  std::vector<bool> appears(nbVar + 1, false);
  clauses.clear();
  ClauseCollector collector(clauses, appears);
  solver.traverse_clauses(collector);

  // Pin every eliminated non-input variable (gone from the clauses) with a unit
  // so the downstream counter does not treat it as a free factor-2 variable.
  for (unsigned v = 1; v <= nbVar; v++) {
    bool input = (v < isInput.size() && isInput[v]);
    if (!input && !appears[v]) {
      eliminated.push_back(Lit::makeLitFalse(v));
      m_nbElim++;
    }
  }

  if (verbose)
    m_out << "c [CADICAL-ELIM] eliminated " << m_nbElim
          << " output var(s); clauses " << clausesBefore << " -> "
          << clauses.size() << " (+ " << m_nbElim << " pinning units)  lits "
          << collector.lits << "\n";
  return true;
}

}  // namespace reducer
}  // namespace bipe
