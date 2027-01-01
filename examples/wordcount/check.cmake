execute_process(COMMAND "${PROGRAM}"
    INPUT_FILE "${CMAKE_CURRENT_LIST_DIR}/input.txt"
    OUTPUT_VARIABLE actual RESULT_VARIABLE status TIMEOUT 5)
file(READ "${CMAKE_CURRENT_LIST_DIR}/expected.txt" expected)
if(NOT "${status}" STREQUAL "0" OR NOT "${actual}" STREQUAL "${expected}")
    message(FATAL_ERROR "wordcount exited with ${status}\nExpected\n${expected}Received\n${actual}")
endif()
