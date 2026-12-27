execute_process(
    COMMAND "${SAOFARA}" --emit-object "${SOURCE}" -o "${OUTPUT}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result EQUAL 0)
    message(FATAL_ERROR
        "Expected object emission to succeed, got ${result}\n"
        "stdout:\n${output}\n"
        "stderr:\n${error}"
    )
endif()

if(NOT EXISTS "${OUTPUT}")
    message(FATAL_ERROR "Object emission did not create '${OUTPUT}'")
endif()

file(REMOVE "${OUTPUT}")
