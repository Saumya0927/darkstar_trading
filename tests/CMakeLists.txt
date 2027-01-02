# GenMC runs these programs from their source (scripts/check_ring_orders.sh). Compiling them here
# keeps them in step with the code they check
add_library(darkstar_genmc_programs OBJECT genmc/ring.cpp)
target_link_libraries(darkstar_genmc_programs PRIVATE darkstar_core darkstar_warnings)
target_compile_options(darkstar_genmc_programs PRIVATE -UNDEBUG)

# Whole system tests of the ping pair, simulated and real.
if(DARKSTAR_PLATFORM STREQUAL "sim")
  # Into bin/, since the seed runner looks for darkstar_sim beside itself.
  add_executable(darkstar_sim sim/sim_main.cpp sim/scenarios.cpp)
  target_link_libraries(darkstar_sim PRIVATE darkstar_sample darkstar_testkit_scenarios darkstar_warnings)
  set_target_properties(darkstar_sim PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

  darkstar_tests(darkstar_tests_sim LABEL sim
    SOURCES sim/StepContract_sim_test.cpp
    LIBS darkstar_sample darkstar_testkit)

  add_test(NAME determinism
    COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/sim/determinism_test.py" --sim $<TARGET_FILE:darkstar_sim>)
  set_tests_properties(determinism PROPERTIES LABELS sim TIMEOUT 600)
else()
  darkstar_tests(darkstar_tests_real LABEL real
    SOURCES real/PingPair_real_test.cpp
    LIBS darkstar_sample darkstar_testkit)
  target_compile_definitions(darkstar_tests_real PRIVATE
    DARKSTAR_PING="$<TARGET_FILE:ping>" DARKSTAR_PONG="$<TARGET_FILE:pong>")
  add_dependencies(darkstar_tests_real ping pong)

  # Replaces the global operator new so it needs its own executable
  # ThreadSanitizer's runtime defines operator new too so the TSan build skips it
  if(NOT CMAKE_CXX_FLAGS MATCHES "sanitize=thread")
    darkstar_tests(darkstar_tests_alloc_real LABEL real
      SOURCES real/HotPathAlloc_real_test.cpp
      LIBS darkstar_sample darkstar_testkit)
  endif()
endif()
