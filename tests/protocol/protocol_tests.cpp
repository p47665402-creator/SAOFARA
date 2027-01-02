#include "saofara/protocol/compiler.hpp"
#include "saofara/protocol/export.hpp"
#include "saofara/protocol/json.hpp"
#include "saofara/protocol/transport.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

#ifndef SAOFARA_SOURCE_DIR
#error "SAOFARA_SOURCE_DIR must be defined for protocol tests"
#endif

namespace {

void fail(const std::string& message) {
    std::cerr << "[FAIL] " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void require(bool condition, const std::string& message) {
    if (!condition) {
        fail(message);
    }
}

[[nodiscard]] std::string read_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);

    if (!input) {
        fail("cannot read " + path);
    }

    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

[[nodiscard]] saofara::protocol::json::Value parse_json(
    const std::string& text,
    const std::string& label
) {
    std::string error;
    std::optional<saofara::protocol::json::Value> value =
        saofara::protocol::json::parse(text, error);

    if (!value) {
        fail(std::string(label) + ": " + error);
    }

    return *value;
}

[[nodiscard]] std::string required_string(
    const saofara::protocol::json::Value& value,
    std::string_view key,
    std::string_view label
) {
    const saofara::protocol::json::Value* member = value.find(key);

    if (member == nullptr || !member->is_string()) {
        fail(std::string(label) + ": missing string field '" + std::string(key) + "'");
    }

    return std::string(member->as_string());
}

[[nodiscard]] const saofara::protocol::json::Value& required_member(
    const saofara::protocol::json::Value& value,
    std::string_view key,
    std::string_view label
) {
    const saofara::protocol::json::Value* member = value.find(key);

    if (member == nullptr) {
        fail(std::string(label) + ": missing field '" + std::string(key) + "'");
    }

    return *member;
}

void test_json_round_trip() {
    saofara::protocol::json::Value object =
        saofara::protocol::json::Value::object();
    object.set(
        "text",
        saofara::protocol::json::Value::string(
            "quote \" slash \\ newline\n tab\t caf\u00e9"
        )
    );
    object.set("enabled", saofara::protocol::json::Value::boolean(true));
    object.set("count", saofara::protocol::json::Value::number(static_cast<std::int64_t>(42)));

    saofara::protocol::json::Value items =
        saofara::protocol::json::Value::array();
    items.push(saofara::protocol::json::Value::number(static_cast<std::int64_t>(1)));
    items.push(saofara::protocol::json::Value::null());
    object.set("items", std::move(items));

    const std::string text = object.dump();
    const auto parsed = parse_json(text, "round trip");
    require(
        required_string(parsed, "text", "round trip") ==
            "quote \" slash \\ newline\n tab\t caf\u00e9",
        "string escaping must round-trip"
    );
    require(
        required_member(parsed, "enabled", "round trip").as_boolean(),
        "boolean must round-trip"
    );
    require(
        required_member(parsed, "count", "round trip").number_text() == "42",
        "number must round-trip"
    );
    require(
        required_member(parsed, "items", "round trip").as_array().size() == 2,
        "array must round-trip"
    );

    const auto unicode = parse_json(
        "{\"text\":\"caf\\u00e9 \\uD83D\\uDE00\"}",
        "unicode"
    );
    const std::string expected_unicode = "caf\xc3\xa9 \xF0\x9F\x98\x80";
    require(
        required_string(unicode, "text", "unicode") == expected_unicode,
        "unicode escapes must decode to UTF-8"
    );

    std::string error;
    require(
        !saofara::protocol::json::parse("{\"x\": [1,}", error).has_value(),
        "malformed JSON must be rejected"
    );
    require(!error.empty(), "malformed JSON must report an error");
    require(
        !saofara::protocol::json::parse("{\"x\":1} trailing", error)
             .has_value(),
        "trailing content must be rejected"
    );
}

void test_diagnostic_schema() {
    saofara::diagnostics::Diagnostic diagnostic =
        saofara::diagnostics::make_diagnostic(
            "SAO-TYPE-001",
            saofara::diagnostics::Severity::Error,
            saofara::diagnostics::Phase::TypeChecking,
            "Type mismatch",
            "fixture.sao",
            saofara::support::SourceSpan{
                {10, 2, 3},
                {15, 2, 8}
            },
            "Use an i32 expression."
        );

    const auto message = parse_json(
        saofara::protocol::diagnostic_message(diagnostic, "req-1").dump(),
        "diagnostic message"
    );
    require(
        required_string(message, "protocol_version", "diagnostic") == "1.0",
        "diagnostic must carry the protocol version"
    );
    require(
        required_string(message, "request_id", "diagnostic") == "req-1",
        "diagnostic must carry the request identifier"
    );
    require(
        required_string(message, "kind", "diagnostic") == "diagnostic",
        "diagnostic message kind must be stable"
    );

    const auto& payload = required_member(message, "diagnostic", "diagnostic");
    require(
        required_string(payload, "code", "diagnostic") == "SAO-TYPE-001",
        "diagnostic code must be exported"
    );
    require(
        required_string(payload, "severity", "diagnostic") == "error",
        "diagnostic severity must be exported"
    );
    require(
        required_string(payload, "phase", "diagnostic") == "type_checking",
        "diagnostic phase must be exported"
    );
    require(
        required_member(payload, "related", "diagnostic").is_array(),
        "related locations must be an array"
    );
    require(
        required_member(payload, "suggestions", "diagnostic")
                .as_array()
                .size() == 1,
        "explanation must be exposed as a suggestion"
    );

    const auto& range = required_member(payload, "range", "diagnostic");
    const auto& start = required_member(range, "start", "diagnostic");
    require(
        required_member(start, "offset", "diagnostic").number_text() == "10",
        "span offsets must be stable"
    );
    require(
        required_member(start, "line", "diagnostic").number_text() == "2",
        "span lines must be stable"
    );
    require(
        required_member(start, "column", "diagnostic").number_text() == "3",
        "span columns must be stable"
    );
}

void test_inspection() {
    const std::string source =
        "enum Shape { Circle(i32), Empty }\n"
        "let mut global: i32 = 1;\n"
        "fn add(a: i32, b: i32) -> i32 {\n"
        "    let sum: i32 = a + b;\n"
        "    return sum;\n"
        "}\n"
        "fn main() -> i32 {\n"
        "    let text: str = \"hello\";\n"
        "    return add(global, 2);\n"
        "}\n";

    saofara::protocol::Analysis analysis =
        saofara::protocol::analyze_source(source, "inspect.sao");
    require(!analysis.has_errors(), "inspection source must be valid");
    require(analysis.program.has_value(), "inspection source must produce AST");

    const auto inspection = parse_json(
        saofara::protocol::inspect_program(*analysis.program, false).dump(),
        "inspection"
    );
    require(
        required_member(inspection, "capabilities", "inspection").is_object(),
        "inspection must expose capabilities"
    );
    require(
        required_member(inspection, "types", "inspection").as_array().size() ==
            19,
        "inspection must expose canonical language types"
    );
    require(
        required_member(inspection, "globals", "inspection").as_array().size() ==
            1,
        "inspection must expose globals"
    );
    require(
        required_member(inspection, "enums", "inspection").as_array().size() ==
            1,
        "inspection must expose enum declarations"
    );
    require(
        required_member(inspection, "functions", "inspection")
                .as_array()
                .size() == 2,
        "inspection must expose functions"
    );

    const auto& functions = required_member(
        inspection,
        "functions",
        "inspection"
    ).as_array();
    const auto& add = functions[0];
    require(
        required_string(add, "name", "inspection") == "add",
        "function order must follow source order"
    );
    require(
        required_member(add, "parameters", "inspection").as_array().size() == 2,
        "parameters must be exported"
    );
    require(
        required_member(add, "locals", "inspection").as_array().size() == 1,
        "locals must be exported"
    );

    require(
        inspection.dump() ==
            saofara::protocol::inspect_program(
                *analysis.program,
                false
            ).dump(),
        "inspection output must be deterministic"
    );
}

void test_ir_export() {
    const std::string source =
        "enum Shape { Circle(i32), Empty }\n"
        "fn widen(value: i32) -> i64 { return value as i64; }\n"
        "fn main() -> i32 {\n"
        "    let shape: Shape = Shape::Circle(4);\n"
        "    let mut value: str = \"a\";\n"
        "    let reference: &mut str = &mut value;\n"
        "    return 0;\n"
        "}\n";

    saofara::protocol::Analysis analysis =
        saofara::protocol::analyze_source(source, "ir.sao");
    require(!analysis.has_errors(), "IR source must be valid");
    require(analysis.program.has_value(), "IR source must produce AST");

    saofara::protocol::Lowering lowering =
        saofara::protocol::lower_program(*analysis.program, true);
    require(lowering.module.has_value(), "IR source must lower");
    require(!lowering.has_errors(), "IR lowering must be clean");

    const std::string text =
        saofara::protocol::ir_module_value(*lowering.module).dump();
    const auto ir = parse_json(text, "IR export");
    const auto& functions = required_member(
        ir,
        "functions",
        "IR export"
    ).as_array();
    require(
        functions.size() == 2,
        "IR export must list both declared functions"
    );
    require(
        required_string(functions[0], "name", "IR export") == "widen",
        "IR export must preserve the first function name"
    );
    require(
        required_string(functions[1], "name", "IR export") == "main",
        "IR export must preserve the second function name"
    );
    require(
        required_member(ir, "globals", "IR export").as_array().empty(),
        "IR export must list globals"
    );
    require(
        text.find("\"enum_construct\"") != std::string::npos,
        "IR export must expose enum construction instructions"
    );
    require(
        text.find("\"kind\":\"numeric_cast\"") != std::string::npos,
        "IR export must name numeric cast instructions"
    );
    require(
        text.find("0x") == std::string::npos,
        "IR export must not contain pointer addresses"
    );
    require(
        text.find("2026-") == std::string::npos,
        "IR export must not contain timestamps"
    );

    const std::string second =
        saofara::protocol::ir_module_value(*lowering.module).dump();
    require(text == second, "IR export must be deterministic");
}

void test_transport_fixture() {
    const std::string requests = read_file(
        std::string(SAOFARA_SOURCE_DIR) + "/tests/protocol/requests.jsonl"
    );
    const std::string expected = read_file(
        std::string(SAOFARA_SOURCE_DIR) + "/tests/protocol/responses.jsonl"
    );

    std::istringstream input(requests);
    std::ostringstream output;
    saofara::protocol::TransportOptions options;
    const int status = saofara::protocol::run_jsonl(input, output, options);
    require(status == 0, "JSONL transport must complete");
    require(
        output.str() == expected,
        "JSONL responses must match the compatibility fixture"
    );

    std::istringstream first_input(requests);
    std::ostringstream first_output;
    std::istringstream second_input(requests);
    std::ostringstream second_output;
    (void)saofara::protocol::run_jsonl(
        first_input,
        first_output,
        options
    );
    (void)saofara::protocol::run_jsonl(
        second_input,
        second_output,
        options
    );
    require(
        first_output.str() == second_output.str(),
        "JSONL transport must be deterministic"
    );
}

void test_transport_request_size_limit() {
    std::string requests(
        saofara::protocol::MAX_JSONL_REQUEST_BYTES,
        ' '
    );
    requests.push_back('\n');
    requests.append(
        saofara::protocol::MAX_JSONL_REQUEST_BYTES + 1,
        ' '
    );
    requests.push_back('\n');
    requests +=
        "{\"request_id\":\"after-limit\",\"operation\":\"capabilities\"}\n";

    std::istringstream input(requests);
    std::ostringstream output;
    saofara::protocol::TransportOptions options;
    const int status = saofara::protocol::run_jsonl(input, output, options);
    require(status == 0, "JSONL size-limit session must complete");

    std::istringstream lines(output.str());
    std::string line;

    std::getline(lines, line);
    const auto boundary = parse_json(line, "boundary request");
    require(
        required_string(
            required_member(boundary, "error", "boundary request"),
            "code",
            "boundary request"
        ) == "SAO-AGENT-003",
        "A request exactly at the byte limit must reach JSON parsing"
    );

    std::getline(lines, line);
    const auto oversized = parse_json(line, "oversized request");
    require(
        required_string(
            required_member(oversized, "error", "oversized request"),
            "code",
            "oversized request"
        ) == "SAO-AGENT-008",
        "An oversized request must use SAO-AGENT-008"
    );

    std::getline(lines, line);
    const auto after = parse_json(line, "request after limit");
    require(
        required_string(after, "status", "request after limit") == "success",
        "The transport must continue after an oversized request"
    );

    std::getline(lines, line);
    require(
        line.empty(),
        "The size-limit session must produce exactly three responses"
    );
}

void test_transport_operations() {
    const std::string requests =
        "{\"protocol_version\":\"1.0\",\"request_id\":\"inspect-ok\","
        "\"operation\":\"inspect\",\"input\":{\"source\":\"fn main() -> i32 "
        "{ let value: i32 = 1; return value; }\",\"source_name\":\"inline.sao\"}}\n"
        "{\"request_id\":\"compile-ok\",\"operation\":\"compile\","
        "\"input\":{\"source\":\"fn main() -> i32 { return 0; }\","
        "\"optimize\":true}}\n"
        "{\"request_id\":\"check-ok\",\"operation\":\"check\","
        "\"input\":{\"source\":\"fn main() -> i32 { return 0; }\","
        "\"source_name\":\"inline-check.sao\"}}\n"
        "{\"request_id\":\"verify-ok\",\"operation\":\"verify\","
        "\"input\":{\"source\":\"fn main() -> i32 requires true; ensures "
        "true; { return 0; }\",\"source_name\":\"inline-verify.sao\"}}\n"
        "{\"request_id\":\"bad-version\",\"protocol_version\":\"9.0\","
        "\"operation\":\"analyze\",\"input\":{\"source\":\"fn main() {}\"}}\n"
        "{\"request_id\":\"unknown\",\"operation\":\"explode\"}\n";

    std::istringstream input(requests);
    std::ostringstream output;
    saofara::protocol::TransportOptions options;
    (void)saofara::protocol::run_jsonl(input, output, options);

    std::istringstream lines(output.str());
    std::string line;

    std::getline(lines, line);
    const auto inspect = parse_json(line, "inspect operation");
    require(
        required_string(inspect, "status", "inspect operation") == "success",
        "inspect operation must succeed"
    );
    require(
        required_member(
            required_member(inspect, "result", "inspect operation"),
            "program",
            "inspect operation"
        ).is_object(),
        "inspect operation must return a program object"
    );

    std::getline(lines, line);
    const auto compile = parse_json(line, "compile operation");
    const auto& compile_result =
        required_member(compile, "result", "compile operation");
    require(
        required_member(compile_result, "ir", "compile operation").is_object(),
        "compile operation must return structured IR"
    );

    std::getline(lines, line);
    const auto check = parse_json(line, "check operation");
    require(
        required_string(check, "status", "check operation") == "success",
        "check operation must succeed"
    );
    require(
        required_member(
            required_member(check, "result", "check operation"),
            "valid",
            "check operation"
        ).as_boolean(),
        "check operation must report a valid program"
    );

    std::getline(lines, line);
    const auto verify = parse_json(line, "verify operation");
    const auto& verify_result =
        required_member(verify, "result", "verify operation");
    require(
        required_member(
            verify_result,
            "verification_ok",
            "verify operation"
        ).as_boolean(),
        "verify operation must report successful verification"
    );
    require(
        required_member(
            verify_result,
            "contracts",
            "verify operation"
        ).as_array().size() == 2,
        "verify operation must report contracts"
    );

    std::getline(lines, line);
    const auto version = parse_json(line, "version operation");
    require(
        required_string(version, "status", "version operation") == "error",
        "unsupported protocol must fail"
    );
    require(
        required_string(
            required_member(version, "error", "version operation"),
            "code",
            "version operation"
        ) == "SAO-AGENT-002",
        "unsupported protocol must use SAO-AGENT-002"
    );

    std::getline(lines, line);
    const auto unknown = parse_json(line, "unknown operation");
    require(
        required_string(
            required_member(unknown, "error", "unknown operation"),
            "code",
            "unknown operation"
        ) == "SAO-AGENT-004",
        "unknown operation must use SAO-AGENT-004"
    );
}

void test_transport_malformed_recovery() {
    const std::string requests =
        "not-json\n"
        "{\"request_id\":\"after-json-error\",\"operation\":\"capabilities\"}\n";

    std::istringstream input(requests);
    std::ostringstream output;
    saofara::protocol::TransportOptions options;
    const int status = saofara::protocol::run_jsonl(input, output, options);
    require(status == 0, "Malformed JSONL session must complete");

    std::istringstream lines(output.str());
    std::string line;

    std::getline(lines, line);
    const auto malformed = parse_json(line, "malformed request");
    require(
        required_string(
            required_member(malformed, "error", "malformed request"),
            "code",
            "malformed request"
        ) == "SAO-AGENT-003",
        "Malformed JSON must use SAO-AGENT-003"
    );

    std::getline(lines, line);
    const auto recovered = parse_json(line, "recovered request");
    require(
        required_string(recovered, "status", "recovered request") == "success",
        "The transport must continue after malformed JSON"
    );
}

void test_transport_stream_error() {
    std::istringstream input;
    input.setstate(std::ios::badbit);
    std::ostringstream output;
    saofara::protocol::TransportOptions options;
    const int status = saofara::protocol::run_jsonl(input, output, options);
    require(status == 1, "A failed JSONL input stream must return failure");

    std::istringstream lines(output.str());
    std::string line;
    std::getline(lines, line);
    const auto failed = parse_json(line, "stream failure");
    require(
        required_string(
            required_member(failed, "error", "stream failure"),
            "code",
            "stream failure"
        ) == "SAO-AGENT-007",
        "A failed JSONL input stream must produce SAO-AGENT-007"
    );
}

void test_capabilities() {
    const auto plain = parse_json(
        saofara::protocol::capabilities_value(false).dump(),
        "capabilities"
    );
    const auto& operations =
        required_member(plain, "operations", "capabilities").as_array();
    bool check_supported = false;
    bool verify_supported = false;
    bool format_supported = true;

    for (const auto& operation : operations) {
        const std::string name =
            required_string(operation, "name", "capabilities");
        const bool supported =
            required_member(operation, "supported", "capabilities")
                .as_boolean();

        if (name == "check") {
            check_supported = supported;
        } else if (name == "verify") {
            verify_supported = supported;
        } else if (name == "format") {
            format_supported = supported;
        }
    }

    require(check_supported, "check must be advertised as supported");
    require(verify_supported, "verify must be advertised as supported");
    require(!format_supported, "format must be advertised as unsupported");

    const auto& plain_features =
        required_member(plain, "language_features", "capabilities").as_array();
    bool plain_native = false;

    for (const auto& feature : plain_features) {
        if (feature.as_string() == "native_backend") {
            plain_native = true;
        }
    }

    require(!plain_native, "disabled LLVM backend must not be advertised");

    const auto llvm = parse_json(
        saofara::protocol::capabilities_value(true).dump(),
        "LLVM capabilities"
    );
    const auto& llvm_features =
        required_member(llvm, "language_features", "LLVM capabilities")
            .as_array();
    bool llvm_native = false;

    for (const auto& feature : llvm_features) {
        if (feature.as_string() == "native_backend") {
            llvm_native = true;
        }
    }

    require(llvm_native, "enabled LLVM backend must be advertised");

    const auto& native_sandbox =
        required_member(plain, "native_sandbox", "capabilities");
    require(
        !required_string(native_sandbox, "backend", "native sandbox").empty(),
        "native sandbox backend must be reported"
    );
    (void)required_member(
        native_sandbox,
        "required_available",
        "native sandbox"
    ).as_boolean();
    (void)required_member(
        native_sandbox,
        "filesystem_restriction",
        "native sandbox"
    ).as_boolean();
    (void)required_member(
        native_sandbox,
        "syscall_filter",
        "native sandbox"
    ).as_boolean();
    (void)required_member(
        native_sandbox,
        "process_containment",
        "native sandbox"
    ).as_boolean();
    (void)required_member(
        native_sandbox,
        "resource_limits",
        "native sandbox"
    ).as_boolean();
    require(
        !required_string(native_sandbox, "detail", "native sandbox").empty(),
        "native sandbox detail must be reported"
    );
}

void test_schema_fixture() {
    const std::string schema = read_file(
        std::string(SAOFARA_SOURCE_DIR) +
        "/schema/saofara-protocol-1.0.schema.json"
    );
    const auto document = parse_json(schema, "protocol schema");
    require(
        required_string(document, "$id", "protocol schema").find("1.0") !=
            std::string::npos,
        "schema id must be versioned"
    );
    require(
        required_member(document, "$defs", "protocol schema").is_object(),
        "schema must define reusable protocol types"
    );
}

void test_tuple_export() {
    const std::string source =
        "fn swap(pair: (i32, i32)) -> (i32, i32) {\n"
        "    return (pair.1, pair.0);\n"
        "}\n"
        "fn main() -> i32 {\n"
        "    let pair: (i32, i32) = swap((20, 22));\n"
        "    return pair.0 + pair.1;\n"
        "}\n";

    saofara::protocol::Analysis analysis =
        saofara::protocol::analyze_source(source, "tuple.sao");
    require(!analysis.has_errors(), "tuple source must be valid");
    require(analysis.program.has_value(), "tuple source must produce AST");

    const auto inspection = parse_json(
        saofara::protocol::inspect_program(*analysis.program, false).dump(),
        "tuple inspection"
    );
    const auto& functions = required_member(
        inspection,
        "functions",
        "tuple inspection"
    ).as_array();
    require(
        required_string(functions[0], "return_type", "tuple inspection") ==
            "(i32, i32)",
        "inspection must export tuple return types"
    );

    const auto& plain_features =
        required_member(
            inspection,
            "capabilities",
            "tuple inspection"
        );
    bool tuple_feature = false;

    for (const auto& feature :
         required_member(plain_features, "language_features", "tuple inspection")
             .as_array()) {
        if (feature.as_string() == "tuple_types") {
            tuple_feature = true;
        }
    }

    require(tuple_feature, "capabilities must advertise tuple_types");

    saofara::protocol::Lowering lowering =
        saofara::protocol::lower_program(*analysis.program, true);
    require(lowering.module.has_value(), "tuple source must lower");

    const std::string text =
        saofara::protocol::ir_module_value(*lowering.module).dump();
    require(
        text.find("(i32, i32)") != std::string::npos,
        "IR export must preserve tuple types"
    );
    require(
        text.find("\"kind\":\"tuple\"") != std::string::npos,
        "IR export must name tuple instructions"
    );
    require(
        text.find("\"kind\":\"extract\"") != std::string::npos,
        "IR export must name tuple extract instructions"
    );
}

void test_array_export() {
    const std::string source =
        "fn sum(values: [i32; 3]) -> i32 {\n"
        "    return values[0] + values[1] + values[2];\n"
        "}\n"
        "fn main() -> i32 {\n"
        "    let values: [i32; 3] = [20, 21, 1];\n"
        "    return sum(values);\n"
        "}\n";

    saofara::protocol::Analysis analysis =
        saofara::protocol::analyze_source(source, "array.sao");
    require(!analysis.has_errors(), "array source must be valid");
    require(analysis.program.has_value(), "array source must produce AST");

    const auto inspection = parse_json(
        saofara::protocol::inspect_program(*analysis.program, false).dump(),
        "array inspection"
    );
    const auto& functions = required_member(
        inspection,
        "functions",
        "array inspection"
    ).as_array();
    require(
        required_string(functions[0], "return_type", "array inspection") ==
            "i32",
        "inspection must export scalar array function returns"
    );

    const auto& parameters = required_member(
        functions[0],
        "parameters",
        "array inspection"
    ).as_array();
    require(
        required_string(parameters[0], "type", "array inspection") ==
            "[i32; 3]",
        "inspection must export array parameter types"
    );

    const auto& plain_features = required_member(
        inspection,
        "capabilities",
        "array inspection"
    );
    bool array_feature = false;

    for (const auto& feature :
         required_member(plain_features, "language_features", "array inspection")
             .as_array()) {
        if (feature.as_string() == "fixed_size_arrays") {
            array_feature = true;
        }
    }

    require(array_feature,
            "capabilities must advertise fixed_size_arrays");

    saofara::protocol::Lowering lowering =
        saofara::protocol::lower_program(*analysis.program, true);
    require(lowering.module.has_value(), "array source must lower");

    const std::string text =
        saofara::protocol::ir_module_value(*lowering.module).dump();
    require(
        text.find("[i32; 3]") != std::string::npos,
        "IR export must preserve array types"
    );
    require(
        text.find("\"kind\":\"array\"") != std::string::npos,
        "IR export must name array instructions"
    );
    require(
        text.find("\"kind\":\"array_get\"") != std::string::npos,
        "IR export must name array get instructions"
    );
}

void test_struct_export() {
    const std::string source =
        "struct Point {\n"
        "    x: i32,\n"
        "    y: i32,\n"
        "}\n"
        "struct Segment { start: Point, end: Point }\n"
        "fn origin() -> Point {\n"
        "    return Point { x: 20, y: 22 };\n"
        "}\n"
        "fn main() -> i32 {\n"
        "    let segment: Segment = Segment {"
        " end: Point { x: 1, y: 2 }, start: origin() };\n"
        "    return segment.start.x + segment.start.y;\n"
        "}\n";

    saofara::protocol::Analysis analysis =
        saofara::protocol::analyze_source(source, "struct.sao");
    require(!analysis.has_errors(), "struct source must be valid");
    require(analysis.program.has_value(), "struct source must produce AST");

    const auto inspection = parse_json(
        saofara::protocol::inspect_program(*analysis.program, false).dump(),
        "struct inspection"
    );
    const auto& structs = required_member(
        inspection,
        "structs",
        "struct inspection"
    ).as_array();
    require(structs.size() == 2, "inspection must export struct declarations");
    require(
        required_string(structs[0], "name", "struct inspection") == "Point",
        "inspection must export struct names"
    );
    const auto& fields = required_member(
        structs[0],
        "fields",
        "struct inspection"
    ).as_array();
    require(fields.size() == 2, "inspection must export struct fields");
    require(
        required_string(fields[1], "name", "struct inspection") == "y",
        "inspection must preserve struct field order"
    );
    require(
        required_string(fields[1], "type", "struct inspection") == "i32",
        "inspection must export struct field types"
    );

    const auto& functions = required_member(
        inspection,
        "functions",
        "struct inspection"
    ).as_array();
    require(
        required_string(functions[0], "return_type", "struct inspection") ==
            "Point",
        "inspection must export nominal struct return types"
    );
    require(
        required_string(functions[1], "return_type", "struct inspection") ==
            "i32",
        "inspection must export scalar struct function returns"
    );

    const auto& parameters = required_member(
        functions[1],
        "parameters",
        "struct inspection"
    ).as_array();
    require(
        parameters.empty(),
        "struct main must not expose parameters"
    );

    const auto& capabilities = required_member(
        inspection,
        "capabilities",
        "struct inspection"
    );
    bool struct_feature = false;

    for (const auto& feature :
         required_member(capabilities, "language_features", "struct inspection")
             .as_array()) {
        if (feature.as_string() == "struct_types") {
            struct_feature = true;
        }
    }

    require(struct_feature, "capabilities must advertise struct_types");

    saofara::protocol::Lowering lowering =
        saofara::protocol::lower_program(*analysis.program, true);
    require(lowering.module.has_value(), "struct source must lower");

    const std::string text =
        saofara::protocol::ir_module_value(*lowering.module).dump();
    require(
        text.find("Point") != std::string::npos,
        "IR export must preserve struct types"
    );
    require(
        text.find("\"kind\":\"struct\"") != std::string::npos,
        "IR export must name struct instructions"
    );
    require(
        text.find("\"kind\":\"field\"") != std::string::npos,
        "IR export must name field instructions"
    );
}

} // namespace

int main() {
    test_json_round_trip();
    test_diagnostic_schema();
    test_inspection();
    test_ir_export();
    test_tuple_export();
    test_array_export();
    test_struct_export();
    test_transport_fixture();
    test_transport_operations();
    test_transport_request_size_limit();
    test_transport_malformed_recovery();
    test_transport_stream_error();
    test_capabilities();
    test_schema_fixture();
    std::cout << "[PASS] protocol tests\n";
    return EXIT_SUCCESS;
}
