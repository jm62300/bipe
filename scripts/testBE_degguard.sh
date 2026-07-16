#!/bin/bash

# $1, bench
# Variant of testBE.sh exercising the resolution path with the fill guard
# ENABLED and a strict tolerance (simplicial-only), to maximally exercise the
# resolution rejection path while checking model-count preservation.

ROOT_PATH="."
SOLVER="$ROOT_PATH/minisat"

BENCH=$1

$SOLVER $BENCH 2>/dev/null > /dev/null
if [ $? -ne 10 ]; then exit 0; fi

# PREPROC (guard on, strict tolerance: simplicial-only)
../c++/build/bipe --preproc.eliminator.limit-elim-fill 1 --preproc.eliminator.max-fill 0 --preproc.eliminator.treewidth-factor 0 --preproc-method sharp-equiv -i $BENCH --print-cnf 1 2>/dev/null > /tmp/saveTest.cnf

COUNTER="./d4 -m counting -i"

$COUNTER $BENCH 2>/dev/null | grep "^s " | cut -d ' ' -f2 | sed 's/ //g' > /tmp/sol1.txt
$COUNTER /tmp/saveTest.cnf 2>/dev/null | grep "^s " | cut -d ' ' -f2 | sed 's/ //g' > /tmp/sol2.txt

rm /tmp/saveTest.cnf
diff /tmp/sol2.txt /tmp/sol1.txt > /dev/null
exit $?
