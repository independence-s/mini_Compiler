
#include "lexer.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

int main(int argc, char* argv[]) {

    if (argc != 2) {

        std::cerr
            << "Usage: minic <source-file>\n";

        return 1;
    }

    std::ifstream file(argv[1], std::ios::binary);

    if (!file.is_open()) {

        std::cerr
            << "无法打开文件："
            << argv[1] << '\n';

        return 1;
    }

    std::ostringstream buffer;

    buffer << file.rdbuf();

    // source 的生命周期必须覆盖 Lexer 的使用过程
    std::string source = buffer.str();

    try {

        minic::Lexer lexer(source);

        auto tokens = lexer.tokenize();

        std::cout
            << "\n========== Token 表 ==========\n";

        std::cout
            << std::left
            << std::setw(10) << "Code"
            << std::setw(22) << "Lexeme"
            << std::setw(10) << "Line"
            << std::setw(10) << "Column"
            << '\n';

        for (const auto& token : tokens) {

            std::cout
                << std::left
                << std::setw(10) << token.code()
                << std::setw(22)
                << (token.kind == minic::TokenKind::End
                    ? "<EOF>"
                    : token.lexeme)
                << std::setw(10) << token.line
                << std::setw(10) << token.column
                << '\n';
        }

        std::cout
            << "==============================\n";

    } catch (const std::exception& e) {

        std::cerr << e.what() << '\n';

        return 1;
    }

    return 0;
}
