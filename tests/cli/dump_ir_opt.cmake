execute_process(
    COMMAND "${SAOFARA}" --dump-ir-opt "${SOURCE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result EQUAL 0)
    message(FATAL_ERROR
        "Expected optimized IR dump to succeed, got ${result}\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()

if(NOT output MATCHES "${PATTERN}")
    message(FATAL_ERROR
        "Optimized IR dump does not match '${PATTERN}'\n"
        "stdout:\n${output}"
    )
endif()
