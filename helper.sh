#!/bin/bash

set -e

if [ "$#" -gt 2 ]; then
    echo "Usage: $0 <build|run|ls> [build_type]"
    exit 1
fi

WORK_TYPE=$1
BUILD_TYPE=$2
BUILD_DIR="build_${BUILD_TYPE}"

if [ "$WORK_TYPE" == "build" ]; then
    cmake -S . -B ${BUILD_DIR} \
        -DCMAKE_CXX_COMPILER=clang++-17 \
        -DCMAKE_C_COMPILER=clang-17 \
        -DCMAKE_BUILD_TYPE=${BUILD_TYPE} \
        -G Ninja
    cd ${BUILD_DIR}
    ninja
    cd -
elif [ "$WORK_TYPE" == "rebuild" ]; then
    cd ${BUILD_DIR}
    ninja
    cd -
elif [ "$WORK_TYPE" == "clean" ]; then
    rm -rf ${BUILD_DIR}
elif [ "$WORK_TYPE" == "run" ]; then
    # ./${BUILD_DIR}/bin/FuseFs -f -d
    ./${BUILD_DIR}/bin/FuseFs -f 
elif [ "$WORK_TYPE" == "ls" ]; then
    ls -R /home/zmy/fuse-test/store
elif [ "$WORK_TYPE" == "mdtest" ]; then
    # mdtest -z 1 -b 2 -I 2 -i 1 -d /home/zmy/fuse-test/mp
    mdtest -n 1 -d /home/zmy/fuse-test/mp
else
    echo "Invalid work type: $WORK_TYPE"
    echo "Usage: $0 <build|run|ls> [build_type]"
    exit 1
fi

