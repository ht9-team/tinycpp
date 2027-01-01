execute_process(COMMAND "${PROGRAM}" OUTPUT_VARIABLE output RESULT_VARIABLE status TIMEOUT 5)
if(NOT "${status}" STREQUAL "0" OR NOT "${output}" STREQUAL "6 jobs, 42 units\n")
    message(FATAL_ERROR "queue-demo exited with ${status}\n${output}")
endif()
