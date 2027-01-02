# Test targets and integration test registration
if(SAOFARA_BUILD_TESTS AND BUILD_TESTING)
    enable_testing()

    # CLI option parsing unit tests
    add_executable(saofara_cli_options_tests
        tests/cli/options_tests.cpp
    )

    target_link_libraries(saofara_cli_options_tests
        PRIVATE saofara_cli
    )

    add_test(
        NAME saofara_cli_options_tests
        COMMAND saofara_cli_options_tests
    )


    # Lexer unit tests
    add_executable(saofara_lexer_tests
        tests/lexer/lexer_tests.cpp
    )

    target_link_libraries(saofara_lexer_tests
        PRIVATE saofara_lexer
    )

    add_test(
        NAME saofara_lexer_tests
        COMMAND saofara_lexer_tests
    )

    # Parser unit tests
    add_executable(saofara_parser_tests
        tests/parser/parser_tests.cpp
    )

    target_link_libraries(saofara_parser_tests
        PRIVATE saofara_runtime saofara_ast_printer
    )

    add_test(
        NAME saofara_parser_tests
        COMMAND saofara_parser_tests
    )

    # Semantic analysis unit tests
    add_executable(saofara_sema_tests
        tests/sema/sema_tests.cpp
    )

    target_link_libraries(saofara_sema_tests
        PRIVATE saofara_runtime
    )

    add_test(
        NAME saofara_sema_tests
        COMMAND saofara_sema_tests
    )

    # Numeric arithmetic tests
    add_executable(saofara_numeric_tests
        tests/numeric/numeric_tests.cpp
    )

    target_link_libraries(saofara_numeric_tests
        PRIVATE saofara_sema
    )

    add_test(
        NAME saofara_numeric_tests
        COMMAND saofara_numeric_tests
    )

    # Floating-point conversion tests
    add_executable(saofara_float_conversion_tests
        tests/numeric/float_conversion_tests.cpp
    )

    target_link_libraries(saofara_float_conversion_tests
        PRIVATE saofara_sema
    )

    add_test(
        NAME saofara_float_conversion_tests
        COMMAND saofara_float_conversion_tests
    )

    # Runtime value invariant tests
    add_executable(saofara_value_tests
        tests/runtime/value_tests.cpp
    )

    target_link_libraries(saofara_value_tests
        PRIVATE saofara_runtime
    )

    add_test(
        NAME saofara_value_tests
        COMMAND saofara_value_tests
    )

    # Runtime I/O host contract tests
    add_executable(saofara_io_host_tests
        tests/runtime/io_host_tests.cpp
    )

    target_link_libraries(saofara_io_host_tests
        PRIVATE saofara_runtime
    )

    add_test(
        NAME saofara_io_host_tests
        COMMAND saofara_io_host_tests
    )

    # Interpreter unit tests
    add_executable(saofara_interpreter_tests
        tests/runtime/interpreter_tests.cpp
    )

    target_link_libraries(saofara_interpreter_tests
        PRIVATE saofara_runtime
    )

    add_test(
        NAME saofara_interpreter_tests
        COMMAND saofara_interpreter_tests
    )

    # SAO-IR unit tests
    add_executable(saofara_ir_tests
        tests/ir/ir_tests.cpp
        tests/ir/ir_header_isolation.cpp
    )

    target_link_libraries(saofara_ir_tests
        PRIVATE saofara_runtime saofara_ir
    )

    add_test(
        NAME saofara_ir_tests
        COMMAND saofara_ir_tests
    )

    # Verification tests
    add_executable(saofara_verify_tests
        tests/verify/verifier_tests.cpp
    )

    target_link_libraries(saofara_verify_tests
        PRIVATE saofara_runtime saofara_verify
    )

    add_test(
        NAME saofara_verify_tests
        COMMAND saofara_verify_tests
    )

    # Ownership and move checking tests
    add_executable(saofara_ownership_tests
        tests/ownership/ownership_tests.cpp
    )

    target_link_libraries(saofara_ownership_tests
        PRIVATE saofara_runtime
    )

    add_test(
        NAME saofara_ownership_tests
        COMMAND saofara_ownership_tests
    )

    # Machine-readable compiler protocol tests
    add_executable(saofara_protocol_tests
        tests/protocol/protocol_tests.cpp
    )

    target_link_libraries(saofara_protocol_tests
        PRIVATE saofara_protocol saofara_runtime saofara_verify
    )

    target_compile_definitions(saofara_protocol_tests
        PRIVATE
            SAOFARA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )

    add_test(
        NAME saofara_protocol_tests
        COMMAND saofara_protocol_tests
    )

    # Native backend tests
    if(TARGET saofara_backend AND SAOFARA_CLANG_EXECUTABLE)
        add_executable(saofara_backend_tests
            tests/backend/llvm_backend_tests.cpp
        )

        target_link_libraries(saofara_backend_tests
            PRIVATE saofara_runtime saofara_ir saofara_backend
        )

        add_test(
            NAME saofara_backend_tests
            COMMAND saofara_backend_tests
        )

        set_tests_properties(
            saofara_backend_tests
            PROPERTIES
                RUN_SERIAL TRUE
        )
    endif()

    # Native execution sandbox tests
    add_executable(saofara_sandbox_child
        tests/sandbox/sandbox_child.cpp
    )

    target_link_libraries(saofara_sandbox_child
        PRIVATE saofara_options
    )

    if(NOT MSVC)
        # The helper exercises the sandbox, not sanitizer behavior. Keeping
        # sanitizer runtimes out of the sandboxed child avoids ptrace-based
        # leak checking conflicting with the seccomp filter.
        target_compile_options(saofara_sandbox_child
            PRIVATE -fno-sanitize=address,undefined)
        target_link_options(saofara_sandbox_child
            PRIVATE -fno-sanitize=address,undefined)
    endif()

    add_executable(saofara_sandbox_tests
        tests/sandbox/sandbox_tests.cpp
    )

    target_link_libraries(saofara_sandbox_tests
        PRIVATE saofara_sandbox
    )

    target_compile_definitions(saofara_sandbox_tests
        PRIVATE
            SAOFARA_SANDBOX_CHILD="$<TARGET_FILE:saofara_sandbox_child>"
    )

    add_test(
        NAME saofara_sandbox_tests
        COMMAND saofara_sandbox_tests
    )

    set_tests_properties(
        saofara_sandbox_tests
        PROPERTIES
            RUN_SERIAL TRUE
            TIMEOUT 30
    )

    # CLI integration test
    if(TARGET saofara)
        add_test(
            NAME saofara_cli_dump_tokens
            COMMAND saofara --dump-tokens
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/tokens.sao"
        )

        set_tests_properties(
            saofara_cli_dump_tokens
            PROPERTIES
                PASS_REGULAR_EXPRESSION "EndOfFile"
        )

        add_test(
            NAME saofara_cli_banner
            COMMAND saofara
        )

        set_tests_properties(
            saofara_cli_banner
            PROPERTIES
                PASS_REGULAR_EXPRESSION
                    "Version: 0.1.1;Compiler status: .*SAO-IR.*interpreter"
        )

        add_test(
            NAME saofara_cli_diagnostics
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/invalid.sao
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_diagnostics.cmake
        )

        add_test(
            NAME saofara_cli_check_valid
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/valid.sao
                -DEXPECTED=0
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_source_size_limit
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/oversized-source.sao
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/source_size_limit.cmake
        )

        add_test(
            NAME saofara_cli_check_semantic
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/semantic_error.sao
                -DEXPECTED=1
                -DCODE=SAO-TYPE-003
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_run
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                -DEXPECTED=42
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_exit.cmake
        )

        add_test(
            NAME saofara_cli_dump_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                -DPATTERN=fn main
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_dump_ir
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                -DPATTERN=module saofara-ir
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ir.cmake
        )

        add_test(
            NAME saofara_cli_dump_ir_opt
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                -DPATTERN=module saofara-ir
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ir_opt.cmake
        )

        add_test(
            NAME saofara_cli_array_run
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/arrays.sao
                -DEXPECTED=42
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_exit.cmake
        )

        add_test(
            NAME saofara_cli_array_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/arrays.sao
                -DPATTERN=array-access
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_array_ir
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/arrays.sao
                -DPATTERN=array.get
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ir.cmake
        )

        add_test(
            NAME saofara_cli_struct_run
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/structs.sao
                -DEXPECTED=42
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_exit.cmake
        )

        add_test(
            NAME saofara_cli_struct_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/structs.sao
                -DPATTERN=struct-literal Segment
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_struct_ir
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/structs.sao
                -DPATTERN== field
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ir.cmake
        )

        add_test(
            NAME saofara_cli_verify
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/contracts.sao
                -DEXPECTED=0
                -DPATTERN=always ensures: proved
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/verify_output.cmake
        )

        add_test(
            NAME saofara_cli_verify_violated
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/contracts_violated.sao
                -DEXPECTED=1
                -DPATTERN=violated
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/verify_output.cmake
        )

        add_test(
            NAME saofara_cli_ownership_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/ownership_move.sao
                -DPATTERN=move source
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_ownership_error
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/ownership_invalid.sao
                -DEXPECTED=1
                -DCODE=SAO-OWN-001
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_borrow_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_move.sao
                -DPATTERN=borrow owner
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_borrow_error
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_invalid.sao
                -DEXPECTED=1
                -DCODE=SAO-OWN-007
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_borrow_mut_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao
                -DPATTERN=borrow mut owner
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_borrow_mut_run
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao
                -DEXPECTED=0
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_exit.cmake
        )

        add_test(
            NAME saofara_cli_borrow_mut_error
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut_invalid.sao
                -DEXPECTED=1
                -DCODE=SAO-OWN-013
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_json_diagnostics
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=check;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/invalid.sao;--diagnostics-format=json;--request-id=req-json"
                -DEXPECTED=1
                "-DPATTERNS=req-json;protocol_version;SAO-LEX-001;kind;response;valid"
                "-DFORBIDDEN=error\\[;0x"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_json_valid
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=check;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/valid.sao;--diagnostics-format=json;--request-id=req-valid"
                -DEXPECTED=0
                "-DPATTERNS=req-valid;protocol_version;true;diagnostics"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_jsonl_diagnostics
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=check;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/invalid.sao;--diagnostics-format=jsonl;--request-id=req-jsonl"
                -DEXPECTED=1
                "-DPATTERNS=req-jsonl;diagnostic;response;SAO-LEX-001;SAO-LEX-003"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_verify_json
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=verify;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/contracts.sao;--diagnostics-format=json;--request-id=req-verify-cli"
                -DEXPECTED=0
                "-DPATTERNS=req-verify-cli;verification_ok;contracts;proved;runtime-checked;requires;ensures"
                "-DFORBIDDEN=error\\[;2026-"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_run_json
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=run;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao;--diagnostics-format=json;--request-id=req-run-cli"
                -DEXPECTED=42
                "-DPATTERNS=req-run-cli;executed;runtime_ok;exit_code;42"
                "-DFORBIDDEN=0x"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_run_json_stdout
            COMMAND \${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=run;\${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/output_builtins.sao;--diagnostics-format=json;--request-id=req-output"
                -DEXPECTED=0
                "-DPATTERNS=req-output;stdout;Hello;SAOFARA;-2048;runtime_ok;true"
                -P \${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_inspect
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=inspect;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao;--request-id=req-inspect"
                -DEXPECTED=0
                "-DPATTERNS=req-inspect;capabilities;functions;globals;symbols;types;operations;&mut str"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_ir_json
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=--dump-ir;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao;--ir-format=json;--request-id=req-ir"
                -DEXPECTED=0
                "-DPATTERNS=req-ir;blocks;instructions;alloca;store_indirect;values;entry"
                "-DFORBIDDEN=0x;2026-"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_capabilities
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=capabilities;--request-id=req-cap"
                -DEXPECTED=0
                "-DPATTERNS=req-cap;diagnostic_formats;language_features;backends;operations;check;verify;llvm"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_protocol_jsonl
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/protocol/requests.jsonl
                -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/protocol/responses.jsonl
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/protocol_transport.cmake
        )

        if(TARGET saofara_backend AND SAOFARA_CLANG_EXECUTABLE)
            add_test(
                NAME saofara_cli_emit_llvm
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DPATTERN=define i32 @main
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/emit_llvm.cmake
            )

            add_test(
                NAME saofara_cli_run_native
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DEXPECTED=42
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_native_best_effort
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DEXPECTED=42
                    -DMODE=best-effort
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_sandbox.cmake
            )

            add_test(
                NAME saofara_cli_native_invalid_sandbox
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DEXPECTED=2
                    -DMODE=unsafe
                    -DPATTERN=unsupported
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_sandbox.cmake
            )

            add_test(
                NAME saofara_cli_borrow_mut_llvm
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao
                    -DPATTERN=store ptr
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/emit_llvm.cmake
            )

            add_test(
                NAME saofara_cli_borrow_mut_native
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao
                    -DEXPECTED=0
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_array_native
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/arrays.sao
                    -DEXPECTED=42
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_struct_native
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/structs.sao
                    -DEXPECTED=42
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_native_exit_127
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/exit_127.sao
                    -DEXPECTED=127
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_native_exit_128
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/exit_128.sao
                    -DEXPECTED=128
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_emit_object
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/saofara_cli_program.o
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/emit_object.cmake
            )
        endif()
    endif()

    message(STATUS
        "SAOFARA compiler tests configured."
    )
endif()

# Configuration summary
message(STATUS "SAOFARA version: ${PROJECT_VERSION}")
message(STATUS "C++ standard: C++${CMAKE_CXX_STANDARD}")
message(STATUS "LLVM enabled: ${SAOFARA_ENABLE_LLVM}")
message(STATUS "Tests enabled: ${SAOFARA_BUILD_TESTS}")
