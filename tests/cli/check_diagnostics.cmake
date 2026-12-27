execute_process(
    COMMAND "${SAOFARA}" --dump-tokens "${SOURCE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result EQUAL 1)
    message(FATAL_ERROR
        "Expected exit code 1, got ${result}\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()

if(NOT output MATCHES "Invalid")
    message(FATAL_ERROR
        "Expected invalid tokens in the token stream\n"
        "stdout:\n${output}"
    )
endif()

if(NOT error MATCHES "SAO-LEX-001")
    message(FATAL_ERROR
        "Missing SAO-LEX-001 diagnostic\n"
        "stderr:\n${error}"
    )
endif()

if(NOT error MATCHES "SAO-LEX-003")
    message(FATAL_ERROR
        "Missing SAO-LEX-003 diagnostic\n"
        "stderr:\n${error}"
    )
endif()
