execute_process(
    COMMAND "${PROGRAM}" --version
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE diagnostic
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_STRIP_TRAILING_WHITESPACE
)
if(NOT status STREQUAL "0" OR NOT output STREQUAL "Pocket Lo-Fi ${VERSION}"
    OR NOT diagnostic STREQUAL "")
    message(FATAL_ERROR "Expected version output. Exit=${status}; stdout=${output}; stderr=${diagnostic}")
endif()
