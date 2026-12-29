if(NOT DEFINED SAOFARA OR NOT DEFINED SOURCE OR NOT DEFINED INPUT)
    message(FATAL_ERROR "SAOFARA, SOURCE and INPUT are required")
endif()

execute_process(
    COMMAND "${SAOFARA}" capabilities --request-id=native-io-sandbox
    OUTPUT_VARIABLE capabilities
    ERROR_VARIABLE capabilities_error
    RESULT_VARIABLE capabilities_result
)

if(NOT capabilities_result EQUAL 0)
    message(FATAL_ERROR
        "Cannot inspect native sandbox capabilities: ${capabilities_error}"
    )
endif()

set(native_args --run-native "${SOURCE}")
if(capabilities MATCHES "\"required_available\": false")
    list(PREPEND native_args --native-sandbox=best-effort)
endif()

execute_process(
    COMMAND "${SAOFARA}" ${native_args}
    INPUT_FILE "${INPUT}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result EQUAL "${EXPECTED_EXIT}")
    message(FATAL_ERROR
        "Expected native exit code ${EXPECTED_EXIT}, got ${result}\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()

if(CHECK_SUM)
    if(NOT output MATCHES "La somme est" OR
       NOT output MATCHES "(^|\n)42(\r?\n|$)")
        message(FATAL_ERROR
            "Native I/O program did not print the expected sum 42.\n"
            "stdout:\n${output}\n"
            "stderr:\n${error}"
        )
    endif()
else()
    if(output MATCHES "La somme est" OR output MATCHES "(^|\n)42(\r?\n|$)")
        message(FATAL_ERROR
            "Invalid native input must not print a sum.\n"
            "stdout:\n${output}\n"
            "stderr:\n${error}"
        )
    endif()
endif()
