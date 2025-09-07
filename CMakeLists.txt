cmake_minimum_required(VERSION 3.28)
project(NanoFs LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    add_link_options(-fuse-ld=lld)
    set(USE_LIBCXX OFF)
    # set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} --gcc-toolchain=/usr/lib/gcc/x86_64-linux-gnu/12")
    # set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -I/usr/include/c++/12")
    # set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -I/usr/include/x86_64-linux-gnu/c++/12")
    # set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -B/usr/lib/gcc/x86_64-linux-gnu/12")
    # set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -L/usr/lib/gcc/x86_64-linux-gnu/12")
    
    # set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} --gcc-toolchain=/usr/lib/gcc/x86_64-linux-gnu/12")
    # set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -B/usr/lib/gcc/x86_64-linux-gnu/12")
    message(STATUS "link to atomic and disable libcxx")
    set(CMAKE_CXX_LINK_FLAGS "${CMAKE_CXX_LINK_FLAGS} -latomic")
endif()

# folly shit
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
    add_compile_options(-msse4.2 -mavx2)
endif()


add_subdirectory("third_party/fmt" EXCLUDE_FROM_ALL)
# add_subdirectory("third_party/googletest" EXCLUDE_FROM_ALL)

set(FOLLY_NO_EXCEPTION_TRACER ON)
add_subdirectory("third_party/folly" EXCLUDE_FROM_ALL)
# 禁用LevelDB测试,不然无法生成googletest目标
# set(LEVELDB_BUILD_TESTS OFF CACHE BOOL "Disable LevelDB tests")
# set(LEVELDB_BUILD_BENCHMARKS OFF CACHE BOOL "Disable LevelDB benchmarks")
# set(LEVELDB_INSTALL OFF CACHE BOOL "Disable LevelDB install")
# add_subdirectory("third_party/leveldb" EXCLUDE_FROM_ALL)
# 禁用rocksdb测试
# set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
# set(USE_RTTI ON)
# set(WITH_TESTS OFF)
# set(WITH_BENCHMARK_TOOLS OFF)
# set(WITH_TOOLS OFF)
# set(WITH_ALL_TESTS OFF)
# add_subdirectory("third_party/rocksdb" EXCLUDE_FROM_ALL)

set (CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Werror -Wpedantic")

set (CMAKE_CXX_FLAGS                     "${CMAKE_CXX_FLAGS} ${COMPILER_FLAGS}")
set (CMAKE_CXX_FLAGS_RELWITHDEBINFO      "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -O3 ${DEBUG_INFO_FLAGS} ${CMAKE_CXX_FLAGS_ADD}")
set (CMAKE_CXX_FLAGS_DEBUG               "${CMAKE_CXX_FLAGS_DEBUG} -O0 ${DEBUG_INFO_FLAGS} -fno-inline ${CMAKE_CXX_FLAGS_ADD}")

set (CMAKE_C_FLAGS                       "${CMAKE_C_FLAGS} ${COMPILER_FLAGS} ${CMAKE_C_FLAGS_ADD}")
set (CMAKE_C_FLAGS_RELWITHDEBINFO        "${CMAKE_C_FLAGS_RELWITHDEBINFO} -O3 ${DEBUG_INFO_FLAGS} ${CMAKE_C_FLAGS_ADD}")
set (CMAKE_C_FLAGS_DEBUG                 "${CMAKE_C_FLAGS_DEBUG} -O0 ${DEBUG_INFO_FLAGS} -fno-inline ${CMAKE_C_FLAGS_ADD}")

set (CMAKE_ASM_FLAGS                     "${CMAKE_ASM_FLAGS} ${COMPILER_FLAGS} ${CMAKE_ASM_FLAGS_ADD}")
set (CMAKE_ASM_FLAGS_RELWITHDEBINFO      "${CMAKE_ASM_FLAGS_RELWITHDEBINFO} -O3 ${DEBUG_INFO_FLAGS} ${CMAKE_ASM_FLAGS_ADD}")
set (CMAKE_ASM_FLAGS_DEBUG               "${CMAKE_ASM_FLAGS_DEBUG} -O0 ${DEBUG_INFO_FLAGS} -fno-inline ${CMAKE_ASM_FLAGS_ADD}")

include(cmake/Target.cmake)
add_subdirectory("src")
