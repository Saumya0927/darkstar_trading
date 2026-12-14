# Types both seams share, and the assertion handler.
add_library(darkstar_platform_common STATIC
  common/src/Assert.cpp)
target_include_directories(darkstar_platform_common PUBLIC common)
target_link_libraries(darkstar_platform_common PRIVATE darkstar_warnings)
target_compile_definitions(darkstar_platform_common PUBLIC
  $<$<BOOL:${DARKSTAR_ASSERTIONS}>:DARKSTAR_ASSERTIONS>)

# The seam this build compiles: real/ or sim/, always with common/.
if(DARKSTAR_PLATFORM STREQUAL "real")
  add_library(darkstar_platform STATIC
    real/src/Clock.cpp
    real/src/File.cpp
    real/src/Machine.cpp
    real/src/Runner.cpp
    real/src/UdpSocket.cpp)
  target_include_directories(darkstar_platform PUBLIC real)
  target_link_libraries(darkstar_platform PUBLIC darkstar_platform_common PRIVATE darkstar_warnings)
else()
  add_library(darkstar_platform STATIC
    sim/src/Clocks.cpp
    sim/src/Disk.cpp
    sim/src/EventLog.cpp
    sim/src/Network.cpp
    sim/src/Tables.cpp
    sim/src/World.cpp)
  target_include_directories(darkstar_platform PUBLIC sim)
  target_link_libraries(darkstar_platform PUBLIC darkstar_platform_common PRIVATE darkstar_warnings)
endif()

darkstar_tests(darkstar_platform_common_tests LABEL unit
  SOURCES test/common/Random_test.cpp test/common/Types_test.cpp
  LIBS darkstar_platform darkstar_testkit)

if(DARKSTAR_PLATFORM STREQUAL "real")
  darkstar_tests(darkstar_platform_kernel_tests LABEL kernel
    SOURCES test/real/Clock_kernel_test.cpp
    LIBS darkstar_platform)
  # Its own executable: the wrapped fdatasync and fsync let it fail a flush and count syncs.
  darkstar_tests(darkstar_platform_file_real_tests LABEL real
    SOURCES test/real/File_real_test.cpp
    LIBS darkstar_platform darkstar_testkit)
  target_link_options(darkstar_platform_file_real_tests PRIVATE
    -Wl,--wrap=fdatasync -Wl,--wrap=fsync)

  # Replaces the global operator new, so it has a program of its own. ThreadSanitizer's runtime
  # defines operator new itself, so that build leaves this test out; every other build runs it.
  if(NOT CMAKE_CXX_FLAGS MATCHES "sanitize=thread")
    darkstar_tests(darkstar_platform_open_alloc_real_tests LABEL real
      SOURCES test/real/OpenFile_alloc_test.cpp
      LIBS darkstar_platform darkstar_testkit)
  endif()

  # A program built through program_main, for the runner tests that need a real process.
  add_executable(darkstar_runner_helper test/real/runner_helper.cpp)
  target_link_libraries(darkstar_runner_helper PRIVATE darkstar_platform darkstar_testkit
    darkstar_warnings)
  darkstar_tests(darkstar_platform_runner_real_tests LABEL real
    SOURCES test/real/Runner_real_test.cpp
    LIBS darkstar_platform darkstar_testkit)
  target_compile_definitions(darkstar_platform_runner_real_tests PRIVATE
    DARKSTAR_RUNNER_HELPER="$<TARGET_FILE:darkstar_runner_helper>")
  add_dependencies(darkstar_platform_runner_real_tests darkstar_runner_helper)
endif()

# The seam's contract, one source built against each platform's seam.
if(DARKSTAR_PLATFORM STREQUAL "real")
  set(contract_label real)
else()
  set(contract_label sim)
endif()
darkstar_tests(darkstar_platform_contract_tests LABEL ${contract_label}
  SOURCES test/contract/Clock_contract.cpp test/contract/File_contract.cpp
          test/contract/Udp_contract.cpp
  LIBS darkstar_platform darkstar_testkit)
if(DARKSTAR_PLATFORM STREQUAL "sim" AND CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
  # The contract over 100 seeds, in the optimized simulation build only, where it is quick.
  add_test(NAME contract_seeds
    COMMAND sh -c "for s in $(seq 1 100); do \"$0\" --seed=$s --gtest_brief=1 > /dev/null || { echo seed $s failed; exit 1; }; done"
            $<TARGET_FILE:darkstar_platform_contract_tests>)
  set_tests_properties(contract_seeds PROPERTIES LABELS sim TIMEOUT 900)
endif()

if(DARKSTAR_PLATFORM STREQUAL "real")
  # The performance budget's benchmarks, run through scripts/bench.sh on the development machine.
  add_executable(darkstar_platform_bench test/real/Seam_bench.cpp)
  target_link_libraries(darkstar_platform_bench PRIVATE darkstar_platform darkstar_testkit
    darkstar_warnings)
  file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bench-files")
  target_compile_definitions(darkstar_platform_bench PRIVATE
    DARKSTAR_BENCH_DIR="${CMAKE_BINARY_DIR}/bench-files")
endif()

if(DARKSTAR_PLATFORM STREQUAL "sim")
  darkstar_tests(darkstar_platform_sim_unit_tests LABEL unit
    SOURCES test/sim/EventLog_test.cpp test/sim/Tables_test.cpp
    LIBS darkstar_platform darkstar_testkit)
  darkstar_tests(darkstar_platform_sim_tests LABEL sim
    SOURCES test/sim/Clocks_sim_test.cpp test/sim/Disk_sim_test.cpp test/sim/Network_sim_test.cpp
            test/sim/Scheduler_sim_test.cpp
    LIBS darkstar_platform darkstar_testkit)
endif()
