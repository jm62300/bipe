/**
 * bipe — equivalence substitution preprocessing pass.
 *
 * Detects binary-implication equivalences (SCC on the implication graph) and
 * SUBSTITUTES the equivalent variables in the clause set, iterating to a
 * fixpoint.  Mirrors Arjun's `must-scc-vrepl` step: replacing equivalent
 * variables (rather than only marking EQUIV gates) collapses the formula so the
 * downstream bipartition reaches a much smaller independent support.
 *
 * Model-count preserving: each removed variable is logically equal (up to sign)
 * to its representative, so it contributes a factor of 1.  Instead of deleting
 * the removed variables from the projected set (which would leave proj < vars
 * and push d4 into projected-counting mode), each one is re-pinned with a unit
 * clause: the projected set, the protected set, nbVar and every surviving
 * variable identifier are left untouched.
 *
 * Protected variables (polarity-sensitive weights) are never substituted away:
 * they always stay class representatives, and two equivalent protected
 * variables are simply not merged.
 */
#pragma once

#include <iostream>

#include "src/utils/Problem.hpp"

namespace bipe {
namespace preproc {

class EquivSubstitution {
 public:
  /**
   * @brief Detect binary equivalences via SCC and substitute them in place,
   *        iterating to fixpoint.
   *
   * @param problem    The CNF; clauses are rewritten in place.  For each
   *                   substituted-away variable a unit clause is appended, so
   *                   nbVar and the projected/protected sets are NOT modified.
   * @param maxIter    Maximum fixpoint iterations (<0 = until no change).
   * @param verbosity  Verbosity level for logging.
   * @param out        Output stream for logging.
   * @return Number of variables removed by substitution (now unit-pinned).
   */
  static unsigned run(Problem& problem, int maxIter, int verbosity,
                      std::ostream& out);
};

}  // namespace preproc
}  // namespace bipe
