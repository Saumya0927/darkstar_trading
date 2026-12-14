include(FetchContent)

set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG        063de7e9578f82b369302001269680b4b1553359  # v1.18.0
  EXCLUDE_FROM_ALL
  SYSTEM)
FetchContent_MakeAvailable(googletest)

# The engine. For changes made to the engine and the system together, configure with
# -DFETCHCONTENT_SOURCE_DIR_DARKSTAR_HFT=<local checkout>.
FetchContent_Declare(
  darkstar_hft
  GIT_REPOSITORY https://github.com/Saumya0927/darkstar_hft.git
  GIT_TAG        e0d37133b0769c076f9619cfc23518f86d762c0b
  EXCLUDE_FROM_ALL
  SYSTEM)
FetchContent_MakeAvailable(darkstar_hft)

# The engine must add its tests and flags only as the top level project; an older engine would
# put its sanitizer flags and tests into this build. Fail loudly instead of building it.
file(READ "${darkstar_hft_SOURCE_DIR}/CMakeLists.txt" darkstar_hft_cmake)
if(NOT darkstar_hft_cmake MATCHES "PROJECT_IS_TOP_LEVEL")
  message(FATAL_ERROR "darkstar_hft at ${darkstar_hft_SOURCE_DIR} predates its consumer guard; "
                      "configure with -DFETCHCONTENT_SOURCE_DIR_DARKSTAR_HFT=<a checkout that has it>")
endif()
