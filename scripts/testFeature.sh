#!/bin/bash

# Parametrized model-count-equivalence test for a single instance.
# Generalization of testBE.sh: lets the caller pass extra bipe options so each
# new feature can be exercised behind its opt-in flag.
#
#   usage: testFeature.sh <bench.cnf> "<extra bipe options>"
#
# Exit codes:
#   0  -> skipped (UNSAT input) OR projected d4 counts match before/after
#   1  -> MISMATCH (counts differ): the feature changed the projected model count
#   2  -> usage / tool error

ROOT_PATH="."
SOLVER="$ROOT_PATH/minisat"
COUNTER="$ROOT_PATH/d4 -m counting -i"
BIPE="../c++/build/bipe"

BENCH="$1"
EXTRA="$2"

if [ -z "$BENCH" ]; then
  echo "usage: testFeature.sh <bench.cnf> \"<extra bipe options>\"" >&2
  exit 2
fi

# Only test satisfiable instances (minisat returns 10 for SAT).
$SOLVER "$BENCH" 2>/dev/null > /dev/null
if [ $? -ne 10 ]; then exit 0; fi

# Preprocess with the sharp-equiv pipeline + the feature flag(s).
$BIPE --preproc-method sharp-equiv $EXTRA -i "$BENCH" --print-cnf 1 \
  2>/dev/null > /tmp/saveTest.cnf

$COUNTER "$BENCH" 2>/dev/null | grep "^s " | cut -d ' ' -f2 | sed 's/ //g' > /tmp/sol1.txt
$COUNTER /tmp/saveTest.cnf 2>/dev/null | grep "^s " | cut -d ' ' -f2 | sed 's/ //g' > /tmp/sol2.txt

rm -f /tmp/saveTest.cnf
diff /tmp/sol2.txt /tmp/sol1.txt > /dev/null
exit $?
