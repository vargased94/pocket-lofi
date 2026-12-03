# ARGS (a ;-list) defaults to one unknown option.
if(NOT DEFINED ARGS)
    set(ARGS --unknown)
endif()
execute_process(
    COMMAND "${PROGRAM}" ${ARGS}
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE diagnostic
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_STRIP_TRAILING_WHITESPACE
)
if(NOT status STREQUAL "2" OR NOT output STREQUAL ""
    OR NOT diagnostic STREQUAL "Usage: pocket-lofi [--version | --theme ID | --smoke-test | --anbernic-dev | --perform-dev [--wav FILE] [--pad ID FILE]... [--theme ID] [--kit DIR] [--save-kit DIR] [--data-root DIR] [--latency-probe] [--audio-frames 128|256|512|1024] [--face-buttons positions|labels]]")
    message(FATAL_ERROR "Expected usage error. Exit=${status}; stdout=${output}; stderr=${diagnostic}")
endif()
