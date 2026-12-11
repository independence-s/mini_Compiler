
#ifndef MINIC_LEXER_HPP
#define MINIC_LEXER_HPP

#include "token.hpp"

#include <string_view>
#include <vector>

namespace minic {

class Lexer {

public:
    explicit Lexer(std::string_view source);

    // 将源代码转换成 Token 序列
    std::vector<Token> tokenize();

private:
    std::string_view source_;

    std::size_t pos_ = 0;

    int line_ = 1;
    int column_ = 1;

    char peek(std::size_t offset = 0) const;

    char advance();

    bool match(char expected);

    void skipTrivia();

    Token scanToken();

    Token makeToken(
        TokenKind kind,
        std::size_t start,
        int line,
        int column
    ) const;

    [[noreturn]] void error(
        int line,
        int column,
        const std::string& message
    ) const;
};

} // namespace minic

#endif
