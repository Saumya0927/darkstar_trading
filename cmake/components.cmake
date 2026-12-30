include(GoogleTest)

# Data kept outside the repository, such as the replayed Nasdaq day in data/itch.
set(DARKSTAR_DATA_DIR "${PROJECT_SOURCE_DIR}/../data" CACHE PATH "Folder holding data the data tests read")

# The layer check compares each component's DEPENDS with cmake/layers.txt through this file.
set(DARKSTAR_DEPENDS_FILE "${CMAKE_BINARY_DIR}/darkstar_depends.txt")
file(WRITE "${DARKSTAR_DEPENDS_FILE}" "")

# One test executable under one CTest label. Each GoogleTest test is its own CTest test.
function(darkstar_tests target)
  cmake_parse_arguments(ARG "" "LABEL" "SOURCES;LIBS" ${ARGN})
  if(NOT ARG_LABEL OR NOT ARG_SOURCES)
    message(FATAL_ERROR "darkstar_tests(${target}) needs LABEL and SOURCES")
  endif()
  add_executable(${target} ${ARG_SOURCES})
  target_link_libraries(${target} PRIVATE ${ARG_LIBS} darkstar_warnings darkstar_testkit_main)
  # PRE_TEST lists the tests when ctest runs, so the build never runs a sanitized binary.
  gtest_discover_tests(${target} DISCOVERY_MODE PRE_TEST PROPERTIES LABELS ${ARG_LABEL})
endfunction()

# Builds darkstar/<name>/ into darkstar_<name>, with one test executable per test role.
function(darkstar_component name)
  cmake_parse_arguments(ARG ""  ""
    "SOURCES;DEPENDS;TESTS;SIM_TESTS;REAL_TESTS;KERNEL_TESTS;DATA_TESTS;BENCHES;FUZZERS" ${ARGN})
  set(lib darkstar_${name})
  set(deps "")
  foreach(dep IN LISTS ARG_DEPENDS)
    if(dep STREQUAL "darkstar_hft")
      list(APPEND deps dhft)
    else()
      list(APPEND deps darkstar_${dep})
    endif()
  endforeach()
  if(ARG_SOURCES)
    add_library(${lib} STATIC ${ARG_SOURCES})
    target_include_directories(${lib} PUBLIC "${PROJECT_SOURCE_DIR}")
    target_link_libraries(${lib} PUBLIC darkstar_platform ${deps} PRIVATE darkstar_warnings)
  else()
    # A component with only headers so far.
    add_library(${lib} INTERFACE)
    target_include_directories(${lib} INTERFACE "${PROJECT_SOURCE_DIR}")
    target_link_libraries(${lib} INTERFACE darkstar_platform ${deps})
  endif()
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
  if(ARG_DATA_TESTS AND DARKSTAR_PLATFORM STREQUAL "real")
    darkstar_tests(${lib}_data_tests LABEL data SOURCES ${ARG_DATA_TESTS} LIBS ${lib})
    target_compile_definitions(${lib}_data_tests PRIVATE DARKSTAR_DATA_DIR="${DARKSTAR_DATA_DIR}")
  endif()
  if(ARG_BENCHES AND DARKSTAR_PLATFORM STREQUAL "real")
    # Run through scripts/bench.sh. Each file's main calls bench_main.
    add_executable(${lib}_bench ${ARG_BENCHES})
    target_link_libraries(${lib}_bench PRIVATE ${lib} darkstar_testkit darkstar_warnings)
    target_compile_definitions(${lib}_bench PRIVATE DARKSTAR_DATA_DIR="${DARKSTAR_DATA_DIR}")
  endif()
  foreach(fuzzer IN LISTS ARG_FUZZERS)
    # X_fuzz.cpp keeps its saved inputs in corpus/X_fuzz/ beside it.
    get_filename_component(stem "${fuzzer}" NAME_WE)
    darkstar_fuzz(${lib}_fuzz_${stem} SOURCE ${fuzzer} CORPUS corpus/${stem} LIBS ${lib})
  endforeach()
endfunction()

# Every preset replays the saved corpus as a unit test. The fuzz preset also builds a libFuzzer
# program that runs 60 s on a copy of the corpus (label fuzz).
function(darkstar_fuzz name)
  cmake_parse_arguments(ARG "" "SOURCE;CORPUS" "LIBS" ${ARGN})
  set(corpus "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_CORPUS}")
  add_executable(${name}_replay ${ARG_SOURCE} "${PROJECT_SOURCE_DIR}/testkit/src/fuzz_replay_main.cpp")
  target_link_libraries(${name}_replay PRIVATE ${ARG_LIBS} darkstar_warnings)
  add_test(NAME ${name}_replay COMMAND ${name}_replay "${corpus}")
  set_tests_properties(${name}_replay PROPERTIES LABELS unit)
  if(DARKSTAR_FUZZ)
    add_executable(${name} ${ARG_SOURCE})
    # Ubuntu's libFuzzer runtime is built against libstdc++, so link that by full path.
    target_link_libraries(${name} PRIVATE ${ARG_LIBS} darkstar_warnings
      /usr/lib/gcc/x86_64-linux-gnu/15/libstdc++.so)
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    add_test(NAME ${name} COMMAND ${CMAKE_COMMAND} -DFUZZER=$<TARGET_FILE:${name}>
      -DCORPUS=${corpus} -DWORK=${CMAKE_BINARY_DIR}/corpus/${name} -DSECONDS=60
      -P "${PROJECT_SOURCE_DIR}/cmake/run_fuzz.cmake")
    set_tests_properties(${name} PROPERTIES LABELS fuzz TIMEOUT 180)
  endif()
endfunction()

# Writes a file's bytes into a header as a constant array, rewriting it only when they change.
function(darkstar_golden_header source header variable)
  file(READ "${source}" hex HEX)
  string(LENGTH "${hex}" digits)
  math(EXPR count "${digits} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," body "${hex}")
  set(text "#pragma once\n#include <array>\ninline constexpr std::array<unsigned char, ${count}> ${variable}{${body}};\n")
  set(old "")
  if(EXISTS "${header}")
    file(READ "${header}" old)
  endif()
  if(NOT old STREQUAL text)
    file(WRITE "${header}" "${text}")
  endif()
endfunction()

# A golden test. RENDER defines golden_render(); the test compares its output for INPUT with
# EXPECTED, both compiled in, so it reads no file. Real builds also get a tool that rewrites EXPECTED.
function(darkstar_golden name)
  cmake_parse_arguments(ARG "" "INPUT;EXPECTED;RENDER" "LIBS" ${ARGN})
  set(input "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_INPUT}")
  set(expected "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_EXPECTED}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}" "${expected}")
  # A new golden test starts with an empty expected file, which update_golden.sh then fills.
  if(NOT EXISTS "${expected}")
    file(TOUCH "${expected}")
  endif()
  set(dir "${CMAKE_CURRENT_BINARY_DIR}/golden/${name}")
  darkstar_golden_header("${input}" "${dir}/golden_input.h" golden_input)
  darkstar_golden_header("${expected}" "${dir}/golden_expected.h" golden_expected)
  add_executable(${name}_golden ${ARG_RENDER} "${PROJECT_SOURCE_DIR}/testkit/src/golden_test_main.cpp")
  target_include_directories(${name}_golden PRIVATE "${dir}")
  target_link_libraries(${name}_golden PRIVATE ${ARG_LIBS} darkstar_testkit darkstar_warnings)
  target_compile_definitions(${name}_golden PRIVATE DARKSTAR_GOLDEN_NAME="${name}")
  add_test(NAME ${name}_golden COMMAND ${name}_golden)
  set_tests_properties(${name}_golden PROPERTIES LABELS unit)
  if(DARKSTAR_PLATFORM STREQUAL "real")
    add_executable(${name}_golden_tool ${ARG_RENDER} "${PROJECT_SOURCE_DIR}/testkit/src/golden_tool_main.cpp")
    target_link_libraries(${name}_golden_tool PRIVATE ${ARG_LIBS} darkstar_warnings)
    target_compile_definitions(${name}_golden_tool PRIVATE
      DARKSTAR_GOLDEN_INPUT="${input}" DARKSTAR_GOLDEN_EXPECTED="${expected}")
    set_target_properties(${name}_golden_tool PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  endif()
endfunction()
