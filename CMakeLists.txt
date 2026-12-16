cmake_minimum_required(VERSION 4.2)
project(darkstar_trading LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(DARKSTAR_PLATFORM "real" CACHE STRING "Which seam this build compiles: real or sim")
set_property(CACHE DARKSTAR_PLATFORM PROPERTY STRINGS real sim)
if(NOT DARKSTAR_PLATFORM MATCHES "^(real|sim)$")
  message(FATAL_ERROR "DARKSTAR_PLATFORM must be real or sim, got '${DARKSTAR_PLATFORM}'")
endif()
option(DARKSTAR_ASSERTIONS "Compile DARKSTAR_ASSERT checks" ON)
option(DARKSTAR_FUZZ "Build fuzz targets as libFuzzer programs" OFF)
set(DARKSTAR_PRESET "none" CACHE STRING "The preset this build directory was configured with")

enable_testing()
include(cmake/compiler.cmake)
include(cmake/dependencies.cmake)
include(cmake/components.cmake)
include(cmake/identity.cmake)

add_subdirectory(platform)
add_subdirectory(testkit)
add_subdirectory(darkstar/sample)

# Simulation has no program binaries. The World starts each program's assemble function.
if(DARKSTAR_PLATFORM STREQUAL "real")
  add_subdirectory(apps/ping)
  add_subdirectory(apps/pong)
endif()
add_subdirectory(tests)
