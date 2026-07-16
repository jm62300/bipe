#!/bin/bash

CUR_PATH=$PWD
cd ..
./clean.sh $@

cd $CUR_PATH
rm -rf build/