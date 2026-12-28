execute_process(
    COMMAND "${SAOFARA}" ${ARGS}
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

foreach(pattern IN LISTS PATTERNS)
    if(NOT output MATCHES "${pattern}")
        message(FATAL_ERROR
            "Machine output does not match '${pattern}'\n"
            "stdout:\n${output}\n"
            "stderr:\n${error}"
        )
    endif()
endforeach()

foreach(pattern IN LISTS FORBIDDEN)
    if(output MATCHES "${pattern}")
        message(FATAL_ERROR
            "Machine output contains forbidden text '${pattern}'\n"
            "stdout:\n${output}"
        )
    endif()
endforeach()

if(error MATCHES "error:\\[")
    message(FATAL_ERROR
        "Machine output must not contain human diagnostics\n"
        "stderr:\n${error}"
    )
endif()
