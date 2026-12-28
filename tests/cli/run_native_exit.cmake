execute_process(
    COMMAND "${SAOFARA}" capabilities --request-id=sandbox-check
    OUTPUT_VARIABLE capabilities
    ERROR_VARIABLE capabilities_error
)

set(native_args --run-native "${SOURCE}")
if(capabilities MATCHES "\"required_available\": false")
    list(PREPEND native_args --native-sandbox=best-effort)
endif()

execute_process(
    COMMAND "${SAOFARA}" ${native_args}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result EQUAL "${EXPECTED}")
    message(FATAL_ERROR
        "Expected native exit code ${EXPECTED}, got ${result}\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()
