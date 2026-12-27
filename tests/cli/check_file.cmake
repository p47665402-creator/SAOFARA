execute_process(
    COMMAND "${SAOFARA}" check "${SOURCE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result EQUAL "${EXPECTED}")
    message(FATAL_ERROR
        "Expected check exit code ${EXPECTED}, got ${result}\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()

if(DEFINED CODE AND NOT error MATCHES "${CODE}")
    message(FATAL_ERROR
        "Missing diagnostic ${CODE}\n"
        "stderr:\n${error}"
    )
endif()
