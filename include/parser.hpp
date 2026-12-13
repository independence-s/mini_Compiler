#ifndef MINIC_PARSER_HPP
#define MINIC_PARSER_HPP

#include "ast.hpp"
#include "token.hpp"

#include <cstddef>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

namespace minic {

class Parser {
public:
    explicit Parser(const std::vector<Token>& tokens);

    std::unique_ptr<Program> parseProgram();

private:
    const std::vector<Token>& tokens_;
    std::size_t current_ = 0;

    const Token& peek(std::size_t offset = 0) const;
    bool isAtEnd() const;
    const Token& advance();
    bool check(TokenKind kind) const;
    bool match(std::initializer_list<TokenKind> kinds);
    const Token& expect(TokenKind kind, const std::string& message);

    [[noreturn]] void error(const std::string& message) const;
    [[noreturn]] void errorAt(const Token& token, const std::string& message) const;

    bool isTypeSpecifier() const;
    Type parseBaseType();
    FunctionDecl parseFunction();
    VarDecl parseDeclarator(Type type, bool parameter);
    std::unique_ptr<BlockStmt> parseBlock();
    std::unique_ptr<BlockStmt> parseControlledBlock();
    std::vector<VarDecl> parseDeclaration();
    StmtPtr parseStatement();
    StmtPtr parseExpressionStatement();
    StmtPtr parseWrite();
    StmtPtr parseReturn();
    StmtPtr parseIf();
    StmtPtr parseWhile();

    ExprPtr parseExpression();
    ExprPtr parseLogicalOr();
    ExprPtr parseLogicalAnd();
    ExprPtr parseEquality();
    ExprPtr parseRelational();
    ExprPtr parseAdditive();
    ExprPtr parseMultiplicative();
    ExprPtr parseUnary();
    ExprPtr parsePostfix();
    ExprPtr parsePrimary();
};

} // namespace minic

#endif
