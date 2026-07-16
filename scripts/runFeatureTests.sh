#!/bin/bash

# Run the model-count-equivalence test over every instanceTest/cnf*.cnf with a
# given set of extra bipe options, and print a PASS/FAIL table.
#
#   usage: runFeatureTests.sh "<extra bipe options>"
#
# Example:
#   ./runFeatureTests.sh ""                                      # baseline
#   ./runFeatureTests.sh "--preproc.eliminator.resolution-growth 1"
#
# Exit code: 0 if all PASS, 1 if any FAIL.

cd "$(dirname "$0")" || exit 2

EXTRA="$1"
INSTANCES="../instanceTest/cnf*.cnf"

pass=0
fail=0
failed_list=""

printf "%-28s %-8s\n" "INSTANCE" "RESULT"
printf "%-28s %-8s\n" "--------" "------"
for f in $INSTANCES; do
  bash ./testFeature.sh "$f" "$EXTRA"
  rc=$?
  name=$(basename "$f")
  if [ $rc -eq 0 ]; then
    printf "%-28s %-8s\n" "$name" "PASS"
    pass=$((pass+1))
  else
    printf "%-28s %-8s\n" "$name" "FAIL"
    fail=$((fail+1))
    failed_list="$failed_list $name"
  fi
done

echo
echo "Options: '$EXTRA'"
echo "PASS: $pass   FAIL: $fail"
if [ $fail -ne 0 ]; then
  echo "Failed:$failed_list"
  exit 1
fi
exit 0
