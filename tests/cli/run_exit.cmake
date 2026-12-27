execute_process(
    COMMAND "${SAOFARA}" run "${SOURCE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result EQUAL "${EXPECTED}")
    message(FATAL_ERROR
        "Expected exit code ${EXPECTED}, got ${result}\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()
