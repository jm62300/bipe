#!/bin/bash

# $1, nb instance to generate
# $2, limit size

cpt=0

while [ $cpt -lt $1 ]
do 
    echo $cpt
    ../cnfuzz | grep -v "^c " > inst$((cpt+1)).cnf    
    nbVar=$(grep "p cnf" inst$((cpt+1)).cnf | cut -d ' ' -f3)
    echo $nbVar
    if [ $nbVar -gt $2 ]; then continue; fi

    ../minisat inst$((cpt+1)).cnf > /dev/null
    if [ $? -ne 10 ]; then continue; fi
    
    cpt=$((cpt + 1))
done