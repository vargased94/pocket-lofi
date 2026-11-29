execute_process(
    COMMAND "${PROGRAM}" --unknown
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE diagnostic
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_STRIP_TRAILING_WHITESPACE
)
if(NOT status STREQUAL "2" OR NOT output STREQUAL ""
    OR NOT diagnostic STREQUAL "Usage: pocket-lofi [--version]")
    message(FATAL_ERROR "Expected usage error. Exit=${status}; stdout=${output}; stderr=${diagnostic}")
endif()
