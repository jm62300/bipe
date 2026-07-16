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
#include "CadicalInprocess.hpp"

#include <cstdlib>

#include "3rdParty/cadical/src/cadical.hpp"

namespace bipe {
namespace reducer {

namespace {

/// Collects CaDiCaL's irredundant clauses back into bipe Lit clauses.
class ClauseCollector : public CaDiCaL::ClauseIterator {
 public:
  std::vector<std::vector<Lit>>& out;
  long long lits = 0;
  explicit ClauseCollector(std::vector<std::vector<Lit>>& o) : out(o) {}
  bool clause(const std::vector<int>& cl) override {
    out.push_back({});
    out.back().reserve(cl.size());
    for (int d : cl) out.back().push_back(Lit::makeLit(std::abs(d), d < 0));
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

bool CadicalInprocess::run(unsigned nbVar,
                           std::vector<std::vector<Lit>>& clauses,
                           const std::vector<bool>& isInput, int rounds,
                           bool verbose, const Timer& timer) {
  m_litsRemoved = 0;
  m_clausesRemoved = 0;
  if (timer.isTimeout() || clauses.empty()) return true;

  long long litsBefore = 0;
  for (const auto& cl : clauses) litsBefore += (long long)cl.size();
  const size_t clausesBefore = clauses.size();

  CaDiCaL::Solver solver;

  // Count-preserving configuration: only model-set-preserving inprocessing.
  // Disable everything that removes a variable or a blocked/conditioned clause.
  solver.set("elim", 0);         // BVE (resolution variable elimination)
  solver.set("fastelim", 0);     // fast BVE preprocessing phase -- NOT guarded
                                 // by "elim"; it eliminates non-frozen vars by
                                 // resolution (clauses go to the extension
                                 // stack), which the fixed()-based pin loop
                                 // below cannot see, so each eliminated output
                                 // var would be left free (count x2 per var).
  solver.set("block", 0);        // blocked-clause elimination
  solver.set("cover", 0);        // covered-clause elimination
  solver.set("decompose", 0);    // SCC / equivalent-literal substitution
  solver.set("congruence", 0);   // gate congruence closure
  solver.set("instantiate", 0);  // variable instantiation
  solver.set("condition", 0);    // (globally) conditioned clause elimination
  solver.set("factor", 0);       // variable factoring (adds variables)
  solver.set("sweep", 0);        // SAT sweeping (substitutes equiv variables)
  // Enable the model-set-preserving passes.
  solver.set("inprocessing", 1);
  solver.set("vivify", 1);    // distillation (CDCL redundant-literal removal)
  solver.set("subsume", 1);   // subsumption
  solver.set("transred", 1);  // transitive reduction of binary implications
  solver.set("probe", 1);     // failed-literal probing (entailed units)

  TimerTerm term(&timer);
  solver.connect_terminator(&term);

  // Declare all variables explicitly (CaDiCaL aborts on undeclared literals
  // when its variable-declaration check is active).
  solver.resize((int)nbVar);

  for (const auto& cl : clauses) {
    for (const Lit& l : cl) solver.add(l.human());
    solver.add(0);
  }

  // Freeze ONLY the input (projected support) variables -- like CadicalEliminate.
  // Freezing keeps a variable's derived units in the main clause set; non-frozen
  // variables have their reconstruction info put on CaDiCaL's extension stack
  // (invisible to traverse_clauses).  So: inputs frozen => their constraints are
  // preserved verbatim; the (functionally-defined) OUTPUT variables may be
  // distilled/fixed, and any that vanish are pinned below.  This lets vivify/
  // subsume actually shorten the output clauses (it was a no-op when ALL vars
  // were frozen), while keeping the count exact.
  for (unsigned v = 1; v <= nbVar; v++)
    if (v < isInput.size() && isInput[v]) solver.freeze((int)v);

  const int res = solver.simplify(rounds);
  solver.disconnect_terminator();

  if (res == 20) {  // proven UNSAT
    clauses.assign(1, std::vector<Lit>());
    if (verbose) m_out << "c [CADICAL-DISTILL] formula proven UNSAT\n";
    return false;
  }

  clauses.clear();
  ClauseCollector collector(clauses);
  solver.traverse_clauses(collector);

  // Re-attach every NON-input variable that no longer occurs.  With elim/block/
  // cover/decompose/... all OFF, a non-frozen variable can only disappear by
  // being FIXED (probe/propagation) -- query its forced polarity and pin it with
  // that exact value (pinning the wrong polarity makes the formula UNSAT → count
  // 0).  A variable CaDiCaL did not fix (fixed()==0) is genuinely free now (all
  // its clauses were removed): leave it unpinned so the counter scores it as the
  // factor-2 variable it is.  Both keep the (projected) model count exact.
  std::vector<bool> appears(nbVar + 1, false);
  for (const auto& cl : clauses)
    for (const Lit& l : cl)
      if (l.var() >= 1 && (unsigned)l.var() <= nbVar) appears[l.var()] = true;
  long long pinned = 0;
  for (unsigned v = 1; v <= nbVar; v++) {
    bool input = (v < isInput.size() && isInput[v]);
    if (input || appears[v]) continue;
    const int f = solver.fixed((int)v);
    if (f > 0) {
      clauses.push_back({Lit::makeLitTrue(v)});
      pinned++;
    } else if (f < 0) {
      clauses.push_back({Lit::makeLitFalse(v)});
      pinned++;
    }  // f == 0: genuinely free, leave unpinned (factor 2).
  }

  m_litsRemoved = litsBefore - collector.lits;
  m_clausesRemoved = (long long)clausesBefore - (long long)clauses.size();
  if (verbose && pinned)
    m_out << "c [CADICAL-DISTILL] pinned " << pinned
          << " distilled-away output var(s)\n";
  if (verbose)
    m_out << "c [CADICAL-DISTILL] clauses " << clausesBefore << " -> "
          << clauses.size() << " (" << m_clausesRemoved << " removed)  lits "
          << litsBefore << " -> " << collector.lits << " (" << m_litsRemoved
          << " removed)\n";
  return true;
}

}  // namespace reducer
}  // namespace bipe
