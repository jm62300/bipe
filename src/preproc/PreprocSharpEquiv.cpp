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

#include "PreprocSharpEquiv.hpp"

#include "EquivSubstitution.hpp"
#include "src/bipartition/methods/Bipartition.hpp"
#include "src/eliminator/BoundedVariableAddition.hpp"
#include "src/eliminator/Eliminator.hpp"
#include "src/eliminator/Probing.hpp"
#include "src/reducer/CadicalEliminate.hpp"
#include "src/reducer/CadicalInprocess.hpp"
#include "src/reducer/Method.hpp"
#include "src/reducer/OracleSparsification.hpp"
#include "src/reducer/OracleVivification.hpp"
#include "src/reducer/Subsumption.hpp"
#include "src/reducer/TernaryResolution.hpp"

namespace bipe {

/**
 * @brief PreprocSharpEquiv::computeBipartition implementation.
 */
bool PreprocSharpEquiv::computeBipartition(Problem& problem,
                                           const OptionPreproc& options,
                                           std::ostream& out, Timer& timer,
                                           std::vector<Var>& input,
                                           std::vector<Gate>& gates) {
  bipartition::Bipartition b;
  std::vector<std::vector<bool>> setOfModels;

  // Phase 1: backbone — discovers forced literals (UNIT gates).
  Problem* formula = b.simplifyBackbone(problem, options.optionBackone, gates,
                                        out, setOfModels, timer);
  if (!formula) {
    // Backbone proved UNSAT.
    problem.getClauses().push_back({});
    if (options.verbosity)
      out << "c [PREPROC SHARP] Formula is UNSAT after backbone\n";
    return false;
  }

  // Phase 2: DAC — discovers functional gates (AND, OR, XOR, EQUIV).
  {
    Problem* dacFormula = b.simplifyDac(*formula, options.optionDac, gates, out,
                                        setOfModels, timer);
    if (dacFormula) {
      delete formula;
      formula = dacFormula;
    }
  }

  // Phase 3: full bipartition - determines the input/output partition.
  // Protected variables are guaranteed to land in `input` by Bipartition::run
  // (see initProblem in Bipartition.cpp).  This call may add further
  // variables to `input` through SAT-based and model-based reasoning.
  std::vector<std::vector<Var>> symGroup;
  b.run(*formula, input, gates, options.optionBipartition, symGroup,
        setOfModels, out, timer, options.verbosity.get());

  delete formula;

  if (options.verbosity)
    out << "c [PREPROC SHARP] Bipartition done - input set size: "
        << input.size() << "\n";
  return true;
}

/**
 * @brief PreprocSharpEquiv::eliminateAndReduce implementation.
 */
void PreprocSharpEquiv::eliminateAndReduce(Problem& problem,
                                           const OptionPreproc& options,
                                           std::ostream& out, Timer& timer,
                                           std::vector<Var>& input,
                                           std::vector<Gate>& gates) {
  const eliminator::OptionEliminator& oe = options.optionEliminator;
  std::vector<Lit> eliminated;

  if (oe.cadicalElim.get()) {
    // PROTOTYPE: replace bipe's eliminate/reduce loop with CaDiCaL elimination
    // (input set frozen).  Arjun architecture; reuses Armin's BVE +
    // inprocessing instead of bipe's hand-rolled eliminator + reducers.
    // Count-preserving because every non-input variable is functionally
    // defined.
    std::vector<bool> isInput(problem.getNbVar() + 1, false);
    for (Var v : input)
      if (v >= 0 && (unsigned)v <= problem.getNbVar()) isInput[v] = true;
    reducer::CadicalEliminate ce(out);
    ce.run(problem.getNbVar(), problem.getClauses(), isInput, eliminated,
           oe.cadicalDistillRounds.get(), oe.bveMaxResolventLen.get(), -1,
           options.verbosity, timer);
    m_stats.elimGate = 0;
    m_stats.elimRes = ce.nbElim();
  } else {
    reducer::Method* rm =
        reducer::Method::makeMethod(options.optionReducer.reducerName, out);

    // Initial reduction pass.
    const unsigned limitNbClauses = problem.getClauses().size();
    rm->run(problem.getNbVar(), problem.getClauses(),
            options.optionReducer.nbIterarion, options.verbosity,
            problem.getClauses(), timer);

    // Alternate reduce ↔ eliminate until no more progress.
    eliminator::Eliminator e;
    unsigned previousSize;
    timer.reset();
    timer.start();

    reducer::Subsumption subsumption(out);
    reducer::OracleVivification oracleVivif(
        out, options.optionBipartition.solverName);
    reducer::OracleSparsification oracleSparsif(
        out, options.optionBipartition.solverName);
    reducer::TernaryResolution ternary(out);
    eliminator::Probing probing(out);
    reducer::CadicalInprocess cadicalReducer(out);

    // Frozen set for the CaDiCaL reducer: only the bipartition input (projected
    // support) is frozen, so vivify/subsume may shorten the
    // functionally-defined output clauses.  Built once (the input set is fixed
    // for this loop).
    std::vector<bool> isInput(problem.getNbVar() + 1, false);
    for (Var v : input)
      if (v >= 0 && (unsigned)v <= problem.getNbVar()) isInput[v] = true;

    // Oracle phase: SAT-proven redundant-literal removal then redundant-clause
    // removal (CMS `oracle-vivif-sparsify`). Both preserve the model count.
    auto oraclePass = [&]() {
      // Primary residual reduction: CaDiCaL inprocessing (Armin's
      // vivify/subsume/ probe/transred, input frozen) when --cadical-reduce is
      // on, otherwise bipe's hand-rolled oracle vivification.  Both are
      // model-count preserving.
      if (oe.cadicalReduce.get())
        cadicalReducer.run(problem.getNbVar(), problem.getClauses(), isInput,
                           oe.cadicalDistillRounds.get(), options.verbosity,
                           timer);
      else if (oe.oracleVivif.get())
        oracleVivif.run(problem.getNbVar(), problem.getClauses(),
                        oe.oracleMaxConflict.get(), oe.oracleVivifMaxTime.get(),
                        oe.oracleVivifCache.get(), oe.oracleVivifGiveup.get(),
                        options.verbosity, timer);
      if (oe.oracleSparsif.get())
        oracleSparsif.run(problem.getNbVar(), problem.getClauses(),
                          oe.oracleMaxConflict.get(),
                          (long long)oe.oracleSparsifMaxCalls.get(),
                          options.verbosity, timer);
    };

    // One eliminate/reduce round.  `grow` drives the staged BVE grow (-1 = use
    // resolution-grow); `runOracle` toggles the per-round oracle-vivif pass.
    auto oneRound = [&](int grow, bool runOracle) {
      // Ternary resolution (Arjun occ-ternary-res): add short entailed
      // resolvents before BVE so elimination can stay short.  Count-preserving.
      if (oe.ternaryRes.get())
        ternary.run(problem.getNbVar(), problem.getClauses(),
                    (long long)oe.ternaryResMaxSteps.get(), options.verbosity,
                    timer);
      e.eliminate(problem.getNbVar(), problem.getClauses(), input, gates,
                  eliminated, options.verbosity, limitNbClauses, timer, oe,
                  grow);
      rm->run(problem.getNbVar(), problem.getClauses(),
              options.optionReducer.nbIterarion, options.verbosity,
              problem.getClauses(), timer);
      // Opt-in oracle vivification + sparsification (SAT-proven redundant
      // literal / clause removal, model-set preserving). Runs before
      // subsumption so the simplified clauses can then be subsumed/removed.
      if (runOracle) oraclePass();
      // Opt-in failed-literal probing (entailed backbone units, model-count
      // preserving). Runs before subsumption so newly fixed units feed it.
      if (oe.probing.get())
        probing.run(problem.getNbVar(), problem.getClauses(), 8,
                    options.verbosity, timer);
      // Opt-in global subsumption + self-subsuming resolution (model-count
      // preserving). Runs after the local reducer so it can mop up redundant
      // clauses across the whole formula, exposing more elimination next round.
      // Skipped under --cadical-reduce: CaDiCaL already subsumes internally.
      if (!oe.cadicalReduce.get() && options.optionReducer.subsumption.get())
        subsumption.run(problem.getNbVar(), problem.getClauses(),
                        options.optionReducer.nbIterarion, options.verbosity,
                        timer);
    };

    const int iter1 = oe.bveGrowIter1.get();
    if (iter1 < 0) {
      // Default single-phase loop (oracle-vivif every round, grow from
      // options).
      do {
        previousSize = eliminated.size();
        oneRound(-1, true);
      } while (eliminated.size() != previousSize);
    } else {
      // Staged schedule (Arjun/Puura): tight-grow BVE before the oracle, then
      // one oracle-vivif pass, then loose-grow BVE after it.
      const int iter2 = oe.bveGrowIter2.get();
      if (options.verbosity)
        out << "c [PREPROC SHARP] Staged BVE: iter1-grow(" << iter1
            << ") iter2-grow(" << iter2 << ")\n";
      // Phase A: pre-oracle, tight grow, no oracle.
      do {
        previousSize = eliminated.size();
        oneRound(iter1, false);
      } while (eliminated.size() != previousSize);
      // Phase B: a single oracle vivif + sparsify pass.
      oraclePass();
      // Phase C: post-oracle, loose grow, oracle each round.
      do {
        previousSize = eliminated.size();
        oneRound(iter2, true);
      } while (eliminated.size() != previousSize);
    }

    // Record elimination statistics (gate vs resolution) accumulated by e.
    m_stats.elimGate = (long long)e.nbElimGate();
    m_stats.elimRes = (long long)e.nbElimResolution();

    delete rm;
  }  // end bipe eliminate/reduce loop (else branch of --cadical-elim)

  // Distill the residual through CaDiCaL inprocessing (Arjun distill-cls
  // analogue): CDCL-strength redundant literal/clause removal that bipe's
  // BCP-only vivification cannot do, shrinking both size and primal-graph
  // treewidth.  Count-preserving: only the INPUT (projected support) set is
  // frozen, so vivify/subsume can shorten the (functionally-defined) output
  // clauses; any output var distilled away is pinned with a unit inside.  Runs
  // on the BVE residual, before the reconstruction units are appended.  Opt-in.
  if (oe.cadicalDistill.get()) {
    std::vector<bool> isInput(problem.getNbVar() + 1, false);
    for (Var v : input)
      if (v >= 0 && (unsigned)v <= problem.getNbVar()) isInput[v] = true;
    reducer::CadicalInprocess distill(out);
    distill.run(problem.getNbVar(), problem.getClauses(), isInput,
                oe.cadicalDistillRounds.get(), options.verbosity, timer);
  }

  // Append one unit clause per eliminated variable so that callers can
  // reconstruct the full model through unit propagation or extension.
  for (auto& l : eliminated) problem.getClauses().push_back({l});

  if (options.verbosity)
    out << "c [PREPROC SHARP] Eliminated " << eliminated.size()
        << " variable(s)\n";

  // Opt-in Bounded Variable Addition (final pass). Adds fresh variables that
  // are projected out (kept out of "c p show"), so the projected count is
  // preserved while the clause count drops. Mirrors Arjun's SBVA stage.
  if (options.optionEliminator.bva.get()) {
    const unsigned nbVarBeforeBva = problem.getNbVar();
    const size_t nbClausesBeforeBva = problem.getClauses().size();
    eliminator::BoundedVariableAddition bva(out);
    bva.run(problem, -1, (unsigned)options.optionEliminator.bvaMaxNewVars.get(),
            (long long)options.optionEliminator.bvaMaxSteps.get(),
            options.verbosity, timer,
            options.optionEliminator.bvaStructured.get());
    m_stats.bvaVars = (long long)problem.getNbVar() - (long long)nbVarBeforeBva;
    m_stats.bvaClsRemoved =
        (long long)nbClausesBeforeBva - (long long)problem.getClauses().size();
  } else {
    m_stats.bvaVars = 0;
    m_stats.bvaClsRemoved = 0;
  }
}

/**
 * @brief PreprocSharpEquiv::run implementation.
 */
void PreprocSharpEquiv::run(Problem& problem, const OptionPreproc& options,
                            std::ostream& out) {
  if (options.verbosity) out << "c [PREPROC SHARP] Start (bipartition + BVE)\n";

  Timer timer(options.timeout);
  if (options.timeout != 0) timer.start();

  if (options.equivSubst.get())
    preproc::EquivSubstitution::run(problem, -1, options.verbosity, out);

  std::vector<Var> input;
  std::vector<Gate> gates;

  if (!computeBipartition(problem, options, out, timer, input, gates)) return;

  // Record bipartition / gate statistics (see PreprocStats).
  m_stats.bipInput = (long long)input.size();
  long long nAnd = 0, nXor = 0, nEquiv = 0;
  for (const Gate& g : gates) {
    switch (g.type) {
      case AND:
      case OR:
        nAnd++;
        break;
      case XOR:
        nXor++;
        break;
      case EQUIV:
        nEquiv++;
        break;
      default:
        break;  // UNIT, ATMOST, RM are not counted here.
    }
  }
  m_stats.gatesAnd = nAnd;
  m_stats.gatesXor = nXor;
  m_stats.gatesEquiv = nEquiv;

  eliminateAndReduce(problem, options, out, timer, input, gates);
}  // run

}  // namespace bipe
