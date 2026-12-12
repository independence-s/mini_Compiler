#include "lexer.hpp"
#include "parser.hpp"
#include "ast.hpp"
#include "semantic.hpp"
#include "llvm_generator.hpp"

#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

void printTokens(const std::vector<minic::Token>& tokens) {
    std::cout << "\n========== Token 表 ==========\n"
              << std::left
              << std::setw(10) << "Code"
              << std::setw(22) << "Lexeme"
              << std::setw(10) << "Line"
              << std::setw(10) << "Column" << '\n';
    for (const auto& token : tokens) {
        std::cout << std::left
                  << std::setw(10) << token.code()
                  << std::setw(22) << (token.kind == minic::TokenKind::End ? "<EOF>" : token.lexeme)
                  << std::setw(10) << token.line
                  << std::setw(10) << token.column << '\n';
    }
}

} // namespace

int main(int argc, char* argv[]) {
    const auto mode = argc > 1 ? std::string_view(argv[1]) : std::string_view{};
    const bool emitIR = (mode == "--emit-llvm");
    if ((emitIR && (argc != 5 || std::string_view(argv[3]) != "-o")) ||
        (!emitIR && argc != 2)) {
        std::cerr << "Usage: minic <source-file>\n"
                     "       minic --emit-llvm <source-file> -o <output.ll>\n";
        return 1;
    }

    const char* inputPath = argv[emitIR ? 2 : 1];
    std::ifstream file(inputPath, std::ios::binary);

    if (!file.is_open()) {

        std::cerr
            << "无法打开文件："
            << inputPath << '\n';

        return 1;
    }

    std::ostringstream buffer;

    buffer << file.rdbuf();

    std::string source = buffer.str();

    try {


        // 词法分析
        minic::Lexer lexer(source);

        auto tokens = lexer.tokenize();

        if (!emitIR) {
            printTokens(tokens);
        }

        // 语法分析
        minic::Parser parser(tokens);
        auto program = parser.parseProgram();
        if (!emitIR) {
            std::cout << "\n========== AST ==========\n";
            minic::astPrint(*program);
            std::cout << "========================\n\n编译前端分析成功！\n";
        }

        // 语义分析
        minic::SemanticAnalyzer analyzer;

        analyzer.analyze(*program);

        if (analyzer.hasErrors()) {

            std::cerr
                << "\n========== Semantic Errors ==========\n";

            for (const auto& error : analyzer.errors()) {
                std::cerr << error << '\n';
            }

            return 1;
        }

        if (!emitIR) {
            std::cout << "\nSemantic analysis passed!\n";
            return 0;
        }

        // Generate and verify before opening the output file.
        const auto ir = minic::LLVMGenerator{}.generate(*program);
        std::ofstream output(argv[4], std::ios::binary);
        output << ir;
        output.close();
        if (!output) {
            std::cerr << "无法写入文件：" << argv[4] << '\n';
            return 1;
        }
    } catch (const std::exception& e) {

        std::cerr << e.what() << '\n';

        return 1;
    }

    return 0;
}
