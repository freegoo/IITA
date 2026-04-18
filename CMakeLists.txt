cmake_minimum_required(VERSION 3.16)
project(iita VERSION 0.1.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to Release when the user didn't specify one.  The hot Dijkstra /
# loading loops are ~3-5× faster when optimised, so Release should be the
# default for everyone who isn't actively debugging.
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Aggressive optimisation for the hot kernels (Dijkstra, BPR update, loading).
# -march=native gives the SIMD / BMI2 / etc on the target host without needing
# to dispatch.  -ffast-math is avoided because the logit uses log/exp in ways
# where loose math identities can hurt numerical stability.
if (NOT MSVC)
    set(IITA_RELEASE_FLAGS "-O3;-march=native;-funroll-loops;-fno-math-errno;-DNDEBUG")
    add_compile_options("$<$<CONFIG:Release>:${IITA_RELEASE_FLAGS}>")
    add_compile_options("$<$<CONFIG:RelWithDebInfo>:-O2;-march=native;-fno-math-errno;-DNDEBUG>")
else()
    add_compile_options("$<$<CONFIG:Release>:/O2;/GL;/DNDEBUG>")
    add_link_options("$<$<CONFIG:Release>:/LTCG>")
endif()

option(IITA_ENABLE_OPENMP "Enable OpenMP parallelism" ON)

set(IITA_VERSION_STRING "ITA 1.4a")
set(IITA_FILE_VERSION "1.4.0.0")
string(REPLACE "." "," IITA_RC_FILE_VERSION "${IITA_FILE_VERSION}")
configure_file(resources/iita_version.rc.in
               ${CMAKE_CURRENT_BINARY_DIR}/iita_version.rc @ONLY)

add_library(iita_core
    src/network.cpp
    src/tntp.cpp
    src/csv.cpp
    src/demand.cpp
    src/shortest_path.cpp
    src/ktrees.cpp
    src/logit.cpp
    src/rng.cpp
    src/ita.cpp
    src/evaluation.cpp
)

target_include_directories(iita_core PUBLIC include)
if (MSVC)
    target_compile_options(iita_core PRIVATE /W4)
else()
    target_compile_options(iita_core PRIVATE -Wall -Wextra)
endif()

if (IITA_ENABLE_OPENMP)
    find_package(OpenMP)
    if (OpenMP_CXX_FOUND)
        target_link_libraries(iita_core PUBLIC OpenMP::OpenMP_CXX)
        target_compile_definitions(iita_core PUBLIC IITA_HAS_OPENMP=1)
    endif()
endif()

set(IITA_MAIN_SOURCES
    apps/run_chicago_sketch.cpp
)

if (WIN32)
    list(APPEND IITA_MAIN_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/iita_version.rc)
endif()

add_executable(run_chicago_sketch ${IITA_MAIN_SOURCES})
target_link_libraries(run_chicago_sketch PRIVATE iita_core)
set_target_properties(run_chicago_sketch PROPERTIES OUTPUT_NAME iita)
target_compile_definitions(run_chicago_sketch PRIVATE
    IITA_VERSION_STRING="${IITA_VERSION_STRING}"
)

add_executable(integerize_only apps/integerize_only.cpp)
target_link_libraries(integerize_only PRIVATE iita_core)

add_executable(eval_only apps/eval_only.cpp)
target_link_libraries(eval_only PRIVATE iita_core)

add_executable(iita_tests
    tests/test_main.cpp
    tests/test_tntp.cpp
    tests/test_demand.cpp
    tests/test_logit.cpp
    tests/test_rng.cpp
    tests/test_ktrees.cpp
    tests/test_dijkstra.cpp
    tests/test_ita.cpp
)
target_link_libraries(iita_tests PRIVATE iita_core)
