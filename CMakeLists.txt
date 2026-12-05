cmake_minimum_required(VERSION 3.16)
project(yubi_bond_engine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

set(YUBI_CORE_SOURCES
    src/conventions/conventions.cpp
    src/market_data/yield_curve.cpp
    src/schedule/schedule.cpp
    src/pricing/pricer.cpp
    src/pricing/elasticity.cpp
    src/runner/batch_runner.cpp
    src/runner/c_api.cpp
    src/bench/latency_bench.cpp
)

# Strict IEEE-754 determinism: -O3 WITHOUT -ffast-math and WITHOUT FMA contraction drift
add_library(yubi_engine SHARED ${YUBI_CORE_SOURCES})
target_include_directories(yubi_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(yubi_engine PUBLIC Threads::Threads)

add_library(yubi_engine_static STATIC ${YUBI_CORE_SOURCES})
target_include_directories(yubi_engine_static PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(yubi_engine_static PUBLIC Threads::Threads)

foreach(tgt yubi_engine yubi_engine_static)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${tgt} PRIVATE
            -O3
            -Wall
            -Wextra
            -fno-fast-math
            -ffp-contract=off
        )
    endif()
endforeach()

add_executable(yubi_bench src/bench/bench_main.cpp)
target_link_libraries(yubi_bench PRIVATE yubi_engine_static Threads::Threads)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(yubi_bench PRIVATE -O3 -fno-fast-math -ffp-contract=off)
endif()

add_executable(yubi_tests tests/unit/test_engine_cpp.cpp)
target_link_libraries(yubi_tests PRIVATE yubi_engine_static Threads::Threads)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(yubi_tests PRIVATE -O3 -fno-fast-math -ffp-contract=off)
endif()
