#!/bin/bash

set -e

if [ "$#" -ne 1 ]; then
    echo "Usage: $0 <build|run|ls>"
    exit 1
fi

WORK_TYPE=$1

if [ "$WORK_TYPE" == "build" ]; then
    cmake -S . -B build \
        -DCMAKE_CXX_COMPILER=clang++-17 \
        -DCMAKE_C_COMPILER=clang-17 \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -G Ninja
    cd build
    ninja
    cd -
elif [ "$WORK_TYPE" == "run" ]; then
    # ./build/bin/FuseFs -f -d 
    ./build/bin/FuseFs
elif [ "$WORK_TYPE" == "ls" ]; then
    ls -R /home/zmy/fuse-test/store
elif [ "$WORK_TYPE" == "mdtest" ]; then
    # mdtest -z 1 -b 2 -I 2 -i 1 -d /home/zmy/fuse-test/mp
    mdtest -n 1 -d /home/zmy/fuse-test/mp
else
    echo "Invalid work type: $WORK_TYPE"
    echo "Usage: $0 <build|run|ls>"
    exit 1
fi

