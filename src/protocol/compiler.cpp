#include "saofara/protocol/compiler.hpp"

#include "saofara/ir/lowerer.hpp"
#include "saofara/ir/optimizer.hpp"
#include "saofara/ir/validator.hpp"
#include "saofara/lexer/lexer.hpp"
#include "saofara/parser/parser.hpp"
#include "saofara/sema/semantic_analyzer.hpp"

#include <utility>

namespace saofara::protocol {

bool Analysis::has_errors() const {
    for (const auto& diagnostic : diagnostics) {
        if (diagnostic.severity == diagnostics::Severity::Error) {
            return true;
        }
    }

    return false;
}

bool Lowering::has_errors() const {
    for (const auto& diagnostic : diagnostics) {
        if (diagnostic.severity == diagnostics::Severity::Error) {
            return true;
        }
    }

    return false;
}

Analysis analyze_source(std::string source, const std::string& path) {
    Analysis analysis;

    lexer::Lexer lexer(source, path);
    auto tokens = lexer.tokenize();
    analysis.diagnostics = lexer.diagnostics();

    if (analysis.has_errors()) {
        return analysis;
    }

    parser::Parser parser(std::move(tokens), path);
    std::optional<ast::Program> parsed = parser.parse();

    for (const auto& diagnostic : parser.diagnostics()) {
        analysis.diagnostics.push_back(diagnostic);
    }

    if (!parsed) {
        return analysis;
    }

    sema::SemanticAnalyzer analyzer(*parsed);
    (void)analyzer.analyze();

    for (const auto& diagnostic : analyzer.diagnostics()) {
        analysis.diagnostics.push_back(diagnostic);
    }

    analysis.program = std::move(parsed);
    return analysis;
}

Lowering lower_program(const ast::Program& program, bool optimize) {
    Lowering lowering;

    ir::Lowerer lowerer(program);
    ir::LoweringResult lowered = lowerer.lower();
    lowering.diagnostics = std::move(lowered.diagnostics);

    if (!lowered.ok) {
        return lowering;
    }

    ir::ValidationResult validation = ir::validate_module(lowered.module);
    lowering.diagnostics.insert(
        lowering.diagnostics.end(),
        validation.diagnostics.begin(),
        validation.diagnostics.end()
    );

    if (!validation.ok) {
        return lowering;
    }

    ir::Module module = std::move(lowered.module);

    if (optimize) {
        ir::OptimizationResult optimized =
            ir::optimize_module(std::move(module));
        module = std::move(optimized.module);

        lowering.diagnostics.insert(
            lowering.diagnostics.end(),
            optimized.diagnostics.begin(),
            optimized.diagnostics.end()
        );

        if (!optimized.ok) {
            return lowering;
        }

        ir::ValidationResult optimized_validation =
            ir::validate_module(module);
        lowering.diagnostics.insert(
            lowering.diagnostics.end(),
            optimized_validation.diagnostics.begin(),
            optimized_validation.diagnostics.end()
        );

        if (!optimized_validation.ok) {
            return lowering;
        }
    }

    lowering.module = std::move(module);
    return lowering;
}

} // namespace saofara::protocol
