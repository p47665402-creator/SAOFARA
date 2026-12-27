execute_process(
    COMMAND "${SAOFARA}" verify "${SOURCE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result EQUAL "${EXPECTED}")
    message(FATAL_ERROR
        "Expected verify exit code ${EXPECTED}, got ${result}\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()

if(PATTERN AND NOT output MATCHES "${PATTERN}")
    message(FATAL_ERROR
        "Verification output does not match '${PATTERN}'\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()
