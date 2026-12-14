file(REMOVE_RECURSE "${WORK}")
file(COPY "${CORPUS}/" DESTINATION "${WORK}")
execute_process(COMMAND "${FUZZER}" "${WORK}" -max_total_time=${SECONDS} -print_final_stats=1
                RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "fuzz target ${FUZZER} failed: ${result}")
endif()
