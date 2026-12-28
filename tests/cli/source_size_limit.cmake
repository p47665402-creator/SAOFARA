if(NOT DEFINED SAOFARA OR NOT DEFINED WORK)
    message(FATAL_ERROR "SAOFARA and WORK are required")
endif()

string(REPEAT "a" 1024 block)
string(REPEAT "${block}" 8193 payload)
file(WRITE "${WORK}" "${payload}")

execute_process(
    COMMAND "${SAOFARA}" check "${WORK}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

file(REMOVE "${WORK}")

if(NOT result EQUAL 2)
    message(FATAL_ERROR
        "Oversized source must return status 2, got ${result}: ${output}${error}")
endif()

if(NOT error MATCHES "8 MiB")
    message(FATAL_ERROR
        "Oversized source error must mention the 8 MiB limit: ${error}")
endif()
