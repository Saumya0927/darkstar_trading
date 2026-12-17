# Test support, linked only into tests, benchmarks, fuzz targets and test programs.
if(DARKSTAR_PLATFORM STREQUAL "real")
  set(testkit_platform_sources src/Bench.cpp src/RunProgram_real.cpp)
else()
  set(testkit_platform_sources src/RunProgram_sim.cpp src/RunWorld.cpp)
endif()
add_library(darkstar_testkit STATIC
  src/Cores.cpp
  src/Golden.cpp
  src/Property.cpp
  src/ScratchDir.cpp
  src/Seed.cpp
  ${testkit_platform_sources})
target_include_directories(darkstar_testkit PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
if(DARKSTAR_PLATFORM STREQUAL "sim")
  target_compile_definitions(darkstar_testkit PRIVATE DARKSTAR_PLATFORM_SIM)
endif()
target_link_libraries(darkstar_testkit PUBLIC darkstar_platform GTest::gtest PRIVATE darkstar_warnings)

# GoogleTest main for every test executable. Adds --seed and prints each test's replay command.
add_library(darkstar_testkit_main STATIC src/test_main.cpp)
target_link_libraries(darkstar_testkit_main PUBLIC darkstar_testkit PRIVATE darkstar_warnings)

darkstar_tests(darkstar_testkit_tests LABEL unit
  SOURCES test/Bench_test.cpp test/Golden_test.cpp test/Property_test.cpp
  LIBS darkstar_testkit)

if(DARKSTAR_PLATFORM STREQUAL "sim")
  darkstar_tests(darkstar_testkit_sim_tests LABEL sim
    SOURCES test/FileSink_sim_test.cpp
    LIBS darkstar_testkit)
endif()

darkstar_golden(Echo INPUT test/golden/Echo.in EXPECTED test/golden/Echo.txt RENDER test/Echo_golden.cpp
  LIBS darkstar_testkit)

darkstar_fuzz(darkstar_testkit_fuzz_Generators
  SOURCE test/Generators_fuzz.cpp
  CORPUS test/corpus/Generators_fuzz
  LIBS darkstar_testkit)

if(DARKSTAR_PLATFORM STREQUAL "real")
  # Timing needs a quiet pinned core, so the bench label keeps this out of the CI test presets.
  add_executable(darkstar_testkit_bench_selftest test/SelfTest_bench.cpp)
  target_link_libraries(darkstar_testkit_bench_selftest PRIVATE darkstar_testkit darkstar_warnings)
  add_test(NAME bench_selftest
    COMMAND "${PROJECT_SOURCE_DIR}/scripts/bench.sh" --self-test
            $<TARGET_FILE:darkstar_testkit_bench_selftest>
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  set_tests_properties(bench_selftest PROPERTIES LABELS bench)
endif()

# Seed runner and scenario main for both platforms. The real build tests them on fake scenarios.
add_executable(darkstar_seeds src/seeds_main.cpp)
target_link_libraries(darkstar_seeds PRIVATE darkstar_testkit darkstar_warnings)
set_target_properties(darkstar_seeds PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_library(darkstar_testkit_scenarios STATIC src/ScenarioMain.cpp)
target_link_libraries(darkstar_testkit_scenarios PUBLIC darkstar_testkit PRIVATE darkstar_warnings)
target_include_directories(darkstar_testkit_scenarios PRIVATE "${DARKSTAR_IDENTITY_DIR}")
add_dependencies(darkstar_testkit_scenarios darkstar_identity)
if(DARKSTAR_PLATFORM STREQUAL "real")
  add_executable(darkstar_fake_sim test/fake_scenarios.cpp)
  target_link_libraries(darkstar_fake_sim PRIVATE darkstar_testkit_scenarios darkstar_warnings)
  set_target_properties(darkstar_fake_sim PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  darkstar_tests(darkstar_testkit_data_tests LABEL data
    SOURCES test/Data_data_test.cpp
    LIBS darkstar_testkit)
  target_compile_definitions(darkstar_testkit_data_tests PRIVATE DARKSTAR_DATA_DIR="${DARKSTAR_DATA_DIR}")
  darkstar_tests(darkstar_testkit_real_tests LABEL real
    SOURCES test/Seeds_real_test.cpp
    LIBS darkstar_testkit)
  target_compile_definitions(darkstar_testkit_real_tests PRIVATE
    DARKSTAR_SEEDS="$<TARGET_FILE:darkstar_seeds>" DARKSTAR_FAKE_SIM="$<TARGET_FILE:darkstar_fake_sim>")
  add_dependencies(darkstar_testkit_real_tests darkstar_seeds darkstar_fake_sim)
endif()
