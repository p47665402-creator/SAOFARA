execute_process(
    COMMAND "${SAOFARA}" --protocol=jsonl
    INPUT_FILE "${INPUT}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result EQUAL 0)
    message(FATAL_ERROR
        "Expected JSONL transport success, got ${result}\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()

file(READ "${EXPECTED_OUTPUT}" expected)
string(REPLACE "\r\n" "\n" expected "${expected}")

if(NOT output STREQUAL expected)
    message(FATAL_ERROR
        "JSONL transport output does not match the compatibility fixture\n"
        "expected:\n${expected}\n"
        "actual:\n${output}\n"
        "stderr:\n${error}"
    )
endif()
