# pl-link: framed messages over a byte stream.
#
# Target: pl::link. Warnings, sanitizers and tests are private to this project and do not affect a
# parent project.

cmake_minimum_required(VERSION 3.25)
project(pl_link VERSION 0.1.0 LANGUAGES C)

# Directory scope, does not affect a parent project.
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PL_LINK_WARNINGS_AS_ERRORS "Treat warnings in pl-link's own targets as errors"
       ${PROJECT_IS_TOP_LEVEL})
set(PL_LINK_SANITIZERS "" CACHE STRING
    "Sanitizers for pl-link's tests, e.g. address,undefined or thread")

if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_CROSSCOMPILING)
    set(pl_link_tests_default ON)
    # C++ is used to verify the headers only.
    set(PL_LINK_CXX ON)
    enable_language(CXX)
else()
    set(pl_link_tests_default OFF)
endif()
option(PL_LINK_BUILD_TESTS "Build pl-link's tests" ${pl_link_tests_default})

if(PL_LINK_BUILD_TESTS)
    # Set before pl is added, so that all code is instrumented.
    if(PL_LINK_SANITIZERS)
        add_compile_options(-fsanitize=${PL_LINK_SANITIZERS} -fno-sanitize-recover=all
                            -fno-omit-frame-pointer)
        add_link_options(-fsanitize=${PL_LINK_SANITIZERS})
    endif()
    enable_testing()
endif()

# Use pl from the parent project if available, otherwise the submodule.
if(NOT TARGET pl::cobs)
    add_subdirectory(external/pl)
endif()

# Private to the targets of this project.
add_library(pl_link_warnings INTERFACE)
target_compile_options(pl_link_warnings INTERFACE
    -Wall -Wextra -Wshadow -Wdouble-promotion -Wpedantic -Wconversion
    $<$<COMPILE_LANGUAGE:C>:-Wstrict-prototypes>
    $<$<COMPILE_LANGUAGE:C>:-Wmissing-prototypes>
    $<$<BOOL:${PL_LINK_WARNINGS_AS_ERRORS}>:-Werror>)

include(cmake/targets.cmake)

add_subdirectory(core)
if(PL_LINK_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    add_subdirectory(tests)
endif()
