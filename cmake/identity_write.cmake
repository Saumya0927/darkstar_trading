# cmake -DSOURCE=<project> -DOUT=<header> -DPRESET=<preset> -P identity_write.cmake
set(commit "unversioned")
set(dirty 0)
execute_process(COMMAND git -C "${SOURCE}" rev-parse --show-toplevel
                OUTPUT_VARIABLE top OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE found)
# Only the project's own repository counts, never a parent folder's.
if(found EQUAL 0 AND top STREQUAL "${SOURCE}")
  execute_process(COMMAND git -C "${SOURCE}" rev-parse HEAD
                  OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE head)
  if(NOT head EQUAL 0)
    set(commit "no-commits")
  endif()
  # --no-optional-locks: reading the status must never write the repository's index.
  execute_process(COMMAND git --no-optional-locks -C "${SOURCE}" status --porcelain
                  OUTPUT_VARIABLE changes ERROR_QUIET)
  if(changes)
    set(dirty 1)
  endif()
endif()
set(text "#pragma once\n#define DARKSTAR_COMMIT \"${commit}\"\n#define DARKSTAR_DIRTY ${dirty}\n#define DARKSTAR_PRESET \"${PRESET}\"\n")
set(old "")
if(EXISTS "${OUT}")
  file(READ "${OUT}" old)
endif()
if(NOT old STREQUAL text)
  file(WRITE "${OUT}" "${text}")
endif()
