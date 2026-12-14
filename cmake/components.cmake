include(GoogleTest)

# The layer check compares each component's DEPENDS with cmake/layers.txt through this file.
set(DARKSTAR_DEPENDS_FILE "${CMAKE_BINARY_DIR}/darkstar_depends.txt")
file(WRITE "${DARKSTAR_DEPENDS_FILE}" "")

# One test executable with one CTest label; each GoogleTest test becomes its own CTest test.
function(darkstar_tests target)
  cmake_parse_arguments(ARG "" "LABEL" "SOURCES;LIBS" ${ARGN})
  if(NOT ARG_LABEL OR NOT ARG_SOURCES)
    message(FATAL_ERROR "darkstar_tests(${target}) needs LABEL and SOURCES")
  endif()
  add_executable(${target} ${ARG_SOURCES})
  target_link_libraries(${target} PRIVATE ${ARG_LIBS} darkstar_warnings darkstar_testkit_main)
  # PRE_TEST: list the tests when ctest runs, never by running a sanitized binary at build time.
  gtest_discover_tests(${target} DISCOVERY_MODE PRE_TEST PROPERTIES LABELS ${ARG_LABEL})
endfunction()

# A component: darkstar/<name>/ built into darkstar_<name>, with one executable per test role.
function(darkstar_component name)
  cmake_parse_arguments(ARG ""  ""
    "SOURCES;DEPENDS;TESTS;SIM_TESTS;REAL_TESTS;KERNEL_TESTS;BENCHES;FUZZERS" ${ARGN})
  if(NOT ARG_SOURCES)
    message(FATAL_ERROR "darkstar_component(${name}) needs SOURCES")
  endif()
  set(lib darkstar_${name})
  add_library(${lib} STATIC ${ARG_SOURCES})
  target_include_directories(${lib} PUBLIC "${PROJECT_SOURCE_DIR}")
  set(deps "")
  foreach(dep IN LISTS ARG_DEPENDS)
    if(dep STREQUAL "darkstar_hft")
      list(APPEND deps dhft)
    else()
      list(APPEND deps darkstar_${dep})
    endif()
  endforeach()
  target_link_libraries(${lib} PUBLIC darkstar_platform ${deps} PRIVATE darkstar_warnings)
  list(JOIN ARG_DEPENDS " " depends_line)
  file(APPEND "${DARKSTAR_DEPENDS_FILE}" "${name}: ${depends_line}\n")

  if(ARG_TESTS)
    darkstar_tests(${lib}_tests LABEL unit SOURCES ${ARG_TESTS} LIBS ${lib})
  endif()
  if(ARG_SIM_TESTS AND DARKSTAR_PLATFORM STREQUAL "sim")
    darkstar_tests(${lib}_sim_tests LABEL sim SOURCES ${ARG_SIM_TESTS} LIBS ${lib})
  endif()
  if(ARG_REAL_TESTS AND DARKSTAR_PLATFORM STREQUAL "real")
    darkstar_tests(${lib}_real_tests LABEL real SOURCES ${ARG_REAL_TESTS} LIBS ${lib})
  endif()
  if(ARG_KERNEL_TESTS AND DARKSTAR_PLATFORM STREQUAL "real")
    darkstar_tests(${lib}_kernel_tests LABEL kernel SOURCES ${ARG_KERNEL_TESTS} LIBS ${lib})
  endif()
  if(ARG_BENCHES AND DARKSTAR_PLATFORM STREQUAL "real")
    # Run on the development machine through scripts/bench.sh; each file's main calls bench_main.
    add_executable(${lib}_bench ${ARG_BENCHES})
    target_link_libraries(${lib}_bench PRIVATE ${lib} darkstar_testkit darkstar_warnings)
  endif()
  foreach(fuzzer IN LISTS ARG_FUZZERS)
    # X_fuzz.cpp keeps its saved inputs in corpus/X_fuzz/ beside it.
    get_filename_component(stem "${fuzzer}" NAME_WE)
    darkstar_fuzz(${lib}_fuzz_${stem} SOURCE ${fuzzer} CORPUS corpus/${stem} LIBS ${lib})
  endforeach()
endfunction()

# A fuzz target, fed bytes only. In the fuzz preset it is a libFuzzer program that runs 60 s on a
# copy of its saved corpus (label fuzz); in every preset its saved corpus replays (label unit).
function(darkstar_fuzz name)
  cmake_parse_arguments(ARG "" "SOURCE;CORPUS" "LIBS" ${ARGN})
  set(corpus "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_CORPUS}")
  add_executable(${name}_replay ${ARG_SOURCE} "${PROJECT_SOURCE_DIR}/testkit/src/fuzz_replay_main.cpp")
  target_link_libraries(${name}_replay PRIVATE ${ARG_LIBS} darkstar_warnings)
  add_test(NAME ${name}_replay COMMAND ${name}_replay "${corpus}")
  set_tests_properties(${name}_replay PROPERTIES LABELS unit)
  if(DARKSTAR_FUZZ)
    add_executable(${name} ${ARG_SOURCE})
    # Ubuntu's libFuzzer runtime is built against GNU's standard library: link it by full path.
    target_link_libraries(${name} PRIVATE ${ARG_LIBS} darkstar_warnings
      /usr/lib/gcc/x86_64-linux-gnu/15/libstdc++.so)
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    add_test(NAME ${name} COMMAND ${CMAKE_COMMAND} -DFUZZER=$<TARGET_FILE:${name}>
      -DCORPUS=${corpus} -DWORK=${CMAKE_BINARY_DIR}/corpus/${name} -DSECONDS=60
      -P "${PROJECT_SOURCE_DIR}/cmake/run_fuzz.cmake")
    set_tests_properties(${name} PROPERTIES LABELS fuzz TIMEOUT 180)
  endif()
endfunction()
