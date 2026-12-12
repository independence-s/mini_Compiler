/*
语法规则
Expression  → LogicalOr

LogicalOr   → LogicalAnd (|| LogicalAnd)*

LogicalAnd  → Equality (&& Equality)*

Equality    → Relational ((== | !=) Relational)*

Relational  → Additive ((< | <= | > | >=) Additive)*

Additive    → Multiplicative ((+ | -) Multiplicative)*

Multiplicative → Unary ((* | / | %) Unary)*

Unary       → (- | !) Unary | Primary

Primary     → id | num | real | char | (Expression)
*/

#include "parser.hpp"

#include <sstream>
#include <stdexcept>
#include <utility>

namespace minic {

// 1. 构造函数

Parser::Parser(const std::vector<Token>& tokens)
    : tokens_(tokens) {

    if (tokens_.empty()) {
        throw std::invalid_argument(
            "Parser: Token sequence is empty"
        );
    }
}

// 2. Token 操作

const Token& Parser::peek(std::size_t offset) const {

    std::size_t index = current_ + offset;

    if (index >= tokens_.size()) {
        return tokens_.back();
    }

    return tokens_[index];
}


bool Parser::isAtEnd() const {
    return current_ >= tokens_.size() || peek().kind == TokenKind::End;
}


const Token& Parser::advance() {

    const Token& token = peek();

    if (!isAtEnd()) {
        ++current_;
    }

    return token;
}


bool Parser::check(TokenKind kind) const {
    return peek().kind == kind;
}


bool Parser::match(std::initializer_list<TokenKind> kinds) {

    for (TokenKind kind : kinds) {

        if (check(kind)) {
            advance();
            return true;
        }
    }

    return false;
}


const Token& Parser::expect(TokenKind kind,const std::string& message) {

    if (check(kind)) {
        return advance();
    }

    error(message);
}


[[noreturn]] void Parser::error(
    const std::string& message
) const {

    errorAt(peek(), message);
}


[[noreturn]] void Parser::errorAt(
    const Token& token,
    const std::string& message
) const {

    std::ostringstream out;

    out << "语法错误：第"
        << token.line << "行，第"
        << token.column << "列："
        << message;

    if (token.kind == TokenKind::End) {
        out << "，遇到文件结束";
    } else {
        out << "，当前 Token 为 '"
            << token.lexeme << "'";
    }

    throw std::runtime_error(out.str());
}


// 3. 程序入口
std::unique_ptr<Program> Parser::parseProgram() {

    // Program -> int main() Block

    const Token& returnType =
        expect(
            TokenKind::KwInt,
            "程序必须以 int main() 开始"
        );

    const Token& functionName =
        expect(
            TokenKind::Identifier,
            "缺少入口函数名称 main"
        );

    if (functionName.lexeme != "main") {
        errorAt(
            functionName,
            "入口函数必须命名为 main"
        );
    }

    expect(TokenKind::LParen, "main 后面缺少左括号");

    expect(TokenKind::RParen, "main 参数列表必须为空");

    auto program = std::make_unique<Program>();

    program->location = {
        returnType.line,
        returnType.column
    };

    program->body = parseBlock();

    // 确保源程序已经完全解析
    expect(
        TokenKind::End,
        "程序结束后存在多余内容"
    );

    return program;
}


// 4. 代码块
std::unique_ptr<BlockStmt> Parser::parseBlock() {

    // Block -> { DeclList StmtList }

    const Token& brace =
        expect(
            TokenKind::LBrace,
            "代码块缺少左花括号"
        );

    auto block = std::make_unique<BlockStmt>(
        SourceLocation{brace.line, brace.column}
    );


    // 首先解析变量声明
    while (
        check(TokenKind::KwInt) ||
        check(TokenKind::KwFloat) ||
        check(TokenKind::KwChar)
    ) {

        auto declarations = parseDeclaration();

        for (auto& declaration : declarations) {
            block->declarations.push_back(
                std::move(declaration)
            );
        }
    }


    // 再解析语句
    while (!check(TokenKind::RBrace) && !isAtEnd()) {

        block->statements.push_back(
            parseStatement()
        );
    }


    expect(
        TokenKind::RBrace,
        "代码块缺少右花括号"
    );

    return block;
}

// 5. 变量声明

std::vector<VarDecl> Parser::parseDeclaration() {

    // Decl -> Type IdList ;

    Token typeToken = advance();

    DataType type;

    switch (typeToken.kind) {

        case TokenKind::KwInt:
            type = DataType::Int;
            break;

        case TokenKind::KwFloat:
            type = DataType::Float;
            break;

        case TokenKind::KwChar:
            type = DataType::Char;
            break;

        default:
            error("不支持的数据类型");
    }


    std::vector<VarDecl> declarations;

    do {

        const Token& name =
            expect(
                TokenKind::Identifier,
                "变量声明缺少变量名称"
            );

        declarations.push_back({
            type,
            name.lexeme,
            {name.line, name.column}
        });

    } while (match({TokenKind::Comma}));


    expect(
        TokenKind::Semicolon,
        "变量声明后缺少分号"
    );

    return declarations;
}



// 6. 语句分派

StmtPtr Parser::parseStatement() {

    if (check(TokenKind::LBrace)) {
        return parseBlock();
    }

    if (check(TokenKind::KwIf)) {
        return parseIf();
    }

    if (check(TokenKind::KwWhile)) {
        return parseWhile();
    }

    if (
        check(TokenKind::Identifier) &&
        peek().lexeme == "write"
    ) {
        return parseWrite();
    }

    if (check(TokenKind::Identifier)) {
        return parseAssignment();
    }

    error("无法识别的语句");
}


// 7. 赋值语句

StmtPtr Parser::parseAssignment() {

    // Assign -> id = Expression ;

    const Token& name =
        expect(
            TokenKind::Identifier,
            "赋值语句缺少变量名称"
        );

    expect(
        TokenKind::Assign,
        "赋值语句缺少赋值运算符"
    );

    auto value = parseExpression();

    expect(
        TokenKind::Semicolon,
        "赋值语句缺少分号"
    );

    return std::make_unique<AssignStmt>(
        name.lexeme,
        std::move(value),
        SourceLocation{name.line, name.column}
    );
}


// 8. 输出语句

StmtPtr Parser::parseWrite() {

    // Write -> write ( Expression ) ;

    const Token& keyword = advance();

    expect(
        TokenKind::LParen,
        "write 后面缺少左括号"
    );

    auto expression = parseExpression();

    expect(
        TokenKind::RParen,
        "write 缺少右括号"
    );

    expect(
        TokenKind::Semicolon,
        "write 语句缺少分号"
    );

    return std::make_unique<WriteStmt>(
        std::move(expression),
        SourceLocation{keyword.line, keyword.column}
    );
}


// 9. IF 语句

StmtPtr Parser::parseIf() {

    // If -> if ( Expression ) Block (else Block)?

    const Token& keyword = advance();

    expect(
        TokenKind::LParen,
        "if 后面缺少左括号"
    );

    auto condition = parseExpression();

    expect(
        TokenKind::RParen,
        "if 条件缺少右括号"
    );

    auto thenBranch = parseBlock();

    std::unique_ptr<BlockStmt> elseBranch;

    if (match({TokenKind::KwElse})) {
        elseBranch = parseBlock();
    }

    return std::make_unique<IfStmt>(
        std::move(condition),
        std::move(thenBranch),
        std::move(elseBranch),
        SourceLocation{keyword.line, keyword.column}
    );
}


// 10. WHILE 语句
StmtPtr Parser::parseWhile() {

    // While -> while ( Expression ) Block

    const Token& keyword = advance();

    expect(
        TokenKind::LParen,
        "while 后面缺少左括号"
    );

    auto condition = parseExpression();

    expect(
        TokenKind::RParen,
        "while 条件缺少右括号"
    );

    auto body = parseBlock();

    return std::make_unique<WhileStmt>(
        std::move(condition),
        std::move(body),
        SourceLocation{keyword.line, keyword.column}
    );
}



// 11. 表达式入口
ExprPtr Parser::parseExpression() {
    return parseLogicalOr();
}



// 12. 逻辑或
ExprPtr Parser::parseLogicalOr() {

    auto expression = parseLogicalAnd();

    while (check(TokenKind::OrOr)) {

        Token op = advance();

        auto right = parseLogicalAnd();

        expression = std::make_unique<BinaryExpr>(
            BinaryOp::LogicalOr,
            std::move(expression),
            std::move(right),
            SourceLocation{op.line, op.column}
        );
    }

    return expression;
}


// 13. 逻辑与
ExprPtr Parser::parseLogicalAnd() {

    auto expression = parseEquality();

    while (check(TokenKind::AndAnd)) {

        Token op = advance();

        auto right = parseEquality();

        expression = std::make_unique<BinaryExpr>(
            BinaryOp::LogicalAnd,
            std::move(expression),
            std::move(right),
            SourceLocation{op.line, op.column}
        );
    }

    return expression;
}


// 14. 相等运算
ExprPtr Parser::parseEquality() {

    auto expression = parseRelational();

    while (
        check(TokenKind::EqualEqual) ||
        check(TokenKind::NotEqual)
    ) {

        Token op = advance();

        BinaryOp operation =
            op.kind == TokenKind::EqualEqual
                ? BinaryOp::Equal
                : BinaryOp::NotEqual;

        auto right = parseRelational();

        expression = std::make_unique<BinaryExpr>(
            operation,
            std::move(expression),
            std::move(right),
            SourceLocation{op.line, op.column}
        );
    }

    return expression;
}


// 15. 关系运算
ExprPtr Parser::parseRelational() {

    auto expression = parseAdditive();

    while (
        check(TokenKind::Less) ||
        check(TokenKind::LessEqual) ||
        check(TokenKind::Greater) ||
        check(TokenKind::GreaterEqual)
    ) {

        Token op = advance();

        BinaryOp operation;

        switch (op.kind) {

            case TokenKind::Less:
                operation = BinaryOp::Less;
                break;

            case TokenKind::LessEqual:
                operation = BinaryOp::LessEqual;
                break;

            case TokenKind::Greater:
                operation = BinaryOp::Greater;
                break;

            case TokenKind::GreaterEqual:
                operation = BinaryOp::GreaterEqual;
                break;

            default:
                error("未知关系运算符");
        }

        auto right = parseAdditive();

        expression = std::make_unique<BinaryExpr>(
            operation,
            std::move(expression),
            std::move(right),
            SourceLocation{op.line, op.column}
        );
    }

    return expression;
}


// 16. 加减
ExprPtr Parser::parseAdditive() {

    auto expression = parseMultiplicative();

    while (
        check(TokenKind::Plus) ||
        check(TokenKind::Minus)
    ) {

        Token op = advance();

        BinaryOp operation =
            op.kind == TokenKind::Plus
                ? BinaryOp::Add
                : BinaryOp::Sub;

        auto right = parseMultiplicative();

        expression = std::make_unique<BinaryExpr>(
            operation,
            std::move(expression),
            std::move(right),
            SourceLocation{op.line, op.column}
        );
    }

    return expression;
}


// 17. 乘除取模

ExprPtr Parser::parseMultiplicative() {

    auto expression = parseUnary();

    while (
        check(TokenKind::Star) ||
        check(TokenKind::Slash) ||
        check(TokenKind::Percent)
    ) {

        Token op = advance();

        BinaryOp operation;

        switch (op.kind) {

            case TokenKind::Star:
                operation = BinaryOp::Mul;
                break;

            case TokenKind::Slash:
                operation = BinaryOp::Div;
                break;

            case TokenKind::Percent:
                operation = BinaryOp::Mod;
                break;

            default:
                error("未知乘除运算符");
        }

        auto right = parseUnary();

        expression = std::make_unique<BinaryExpr>(
            operation,
            std::move(expression),
            std::move(right),
            SourceLocation{op.line, op.column}
        );
    }

    return expression;
}


// 18. 一元运算

ExprPtr Parser::parseUnary() {

    if (
        check(TokenKind::Minus) ||
        check(TokenKind::Not)
    ) {

        Token op = advance();

        UnaryOp operation =
            op.kind == TokenKind::Minus
                ? UnaryOp::Negate
                : UnaryOp::LogicalNot;

        auto operand = parseUnary();

        return std::make_unique<UnaryExpr>(
            operation,
            std::move(operand),
            SourceLocation{op.line, op.column}
        );
    }

    return parsePrimary();
}


// 19. 基本表达式

ExprPtr Parser::parsePrimary() {

    if (
        check(TokenKind::IntegerLiteral) ||
        check(TokenKind::RealLiteral) ||
        check(TokenKind::CharacterLiteral)
    ) {

        Token token = advance();

        LiteralKind kind;

        switch (token.kind) {

            case TokenKind::IntegerLiteral:
                kind = LiteralKind::Integer;
                break;

            case TokenKind::RealLiteral:
                kind = LiteralKind::Real;
                break;

            case TokenKind::CharacterLiteral:
                kind = LiteralKind::Character;
                break;

            default:
                error("未知字面量类型");
        }

        return std::make_unique<LiteralExpr>(
            kind,
            token.lexeme,
            SourceLocation{token.line, token.column}
        );
    }


    if (check(TokenKind::Identifier)) {

        Token token = advance();

        return std::make_unique<IdentifierExpr>(
            token.lexeme,
            SourceLocation{token.line, token.column}
        );
    }


    if (match({TokenKind::LParen})) {

        auto expression = parseExpression();

        expect(
            TokenKind::RParen,
            "表达式缺少右括号"
        );

        return expression;
    }


    error("无法识别的表达式");
}

} // namespace minic
