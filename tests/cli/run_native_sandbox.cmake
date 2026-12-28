execute_process(
    COMMAND "${SAOFARA}" --run-native "--native-sandbox=${MODE}" "${SOURCE}"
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

if(DEFINED PATTERN AND NOT error MATCHES "${PATTERN}")
    message(FATAL_ERROR
        "Expected stderr to match '${PATTERN}'\n"
        "stderr:\n${error}"
    )
endif()
