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
#pragma once

#include <ostream>
#include <string>

namespace bipe {

/**
 * @brief Machine-parseable record describing one preprocessing run.
 *
 * Emitted as a single `c [STATS] key=val ...` line (see `print`) only at
 * verbosity >= 3, so default runs are unaffected.  It lets a cluster sweep
 * correlate the preprocessed formula's descriptors (projected-set size,
 * estimated treewidth, clause/literal counts) with the downstream counter's
 * runtime.
 *
 * Universal fields (sizes, treewidth, time) are filled by PreprocManager for
 * every method.  The method-specific fields (gates, eliminations, bipartition
 * input set, BVA) are filled by PreprocSharpEquiv; for the other methods they
 * stay at the -1 "not applicable" sentinel.
 */
struct PreprocStats {
  // Universal — filled by PreprocManager (before/after the chosen method).
  std::string method = "?";   ///< Preprocessing method name.
  long long varsIn = -1;      ///< #variables before.
  long long varsOut = -1;     ///< #variables after (BVA may grow this).
  long long clausesIn = -1;   ///< #clauses before.
  long long clausesOut = -1;  ///< #clauses after.
  long long litsIn = -1;      ///< total #literals before.
  long long litsOut = -1;     ///< total #literals after.
  long long projIn = -1;      ///< projected-set size before.
  long long projOut = -1;     ///< projected-set size after (≈ counted support).
  long long twIn = -1;        ///< estimated primal treewidth (degeneracy) before.
  long long twOut = -1;       ///< estimated primal treewidth (degeneracy) after.
  double tTotal = -1.0;       ///< total preprocessing wall time (seconds).

  // Sharp-equiv specific — left at -1 by the other methods.
  long long bipInput = -1;    ///< bipartition input-set size (the lever vs arjun).
  long long gatesAnd = -1;    ///< #AND/OR gates detected.
  long long gatesXor = -1;    ///< #XOR gates detected.
  long long gatesEquiv = -1;  ///< #EQUIV gates detected.
  long long elimGate = -1;    ///< #variables eliminated by gate substitution.
  long long elimRes = -1;     ///< #variables eliminated by resolution.
  long long bvaVars = -1;     ///< #fresh variables added by BVA.
  long long bvaClsRemoved = -1;  ///< net #clauses removed by BVA.

  /// Emit the single-line `c [STATS] ...` record (-1 means "not applicable").
  void print(std::ostream& os) const {
    os << "c [STATS]"
       << " method=" << method
       << " vars=" << varsIn << "->" << varsOut
       << " cls=" << clausesIn << "->" << clausesOut
       << " lits=" << litsIn << "->" << litsOut
       << " proj=" << projIn << "->" << projOut
       << " tw=" << twIn << "->" << twOut
       << " gates=" << gatesAnd << "/" << gatesXor << "/" << gatesEquiv
       << " elim=" << elimGate << "g/" << elimRes << "r"
       << " bip_input=" << bipInput
       << " bva=" << bvaVars << "/" << bvaClsRemoved
       << " t_total=" << tTotal << "\n";
  }
};

}  // namespace bipe
