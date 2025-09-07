rm -rf ./build
cmake -S . -B build \
    -DCMAKE_CXX_COMPILER=clang++-14 \
    -DCMAKE_C_COMPILER=clang-14 \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -G Ninja
# cd build
# ninja 
# cd -
