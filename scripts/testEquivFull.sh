#!/bin/bash

# $1, bench

ROOT_PATH="."
SOLVER="$ROOT_PATH/minisat"

BENCH=$1
#cp $1 /tmp/save.cnf
#grep "p show" /tmp/1test.cnf >> /tmp/save.cnf
#BENCH=/tmp/save.cnf

$SOLVER $BENCH > /dev/null
if [ $? -ne 10 ]; then exit 0; fi

# PREPROC
../c++/build/bipe -m equiv-full -i $BENCH
exit $?
