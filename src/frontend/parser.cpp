/*
语法规则
Expression  → LogicalOr

LogicalOr   → LogicalAnd (|| LogicalAnd)*

LogicalAnd  → Equality (&& Equality)*

Equality    → Relational ((== | !=) Relational)*

Relational  → Additive ((< | <= | > | >=) Additive)*

Additive    → Multiplicative ((+ | -) Multiplicative)*

Multiplicative → Unary ((* | / | %) Unary)*

Unary       → (- | ! | & | *) Unary | Postfix
Postfix     → Primary ([Expression] | (ArgumentList?))*
Primary     → id | num | real | char | string | (Expression)
*/

#include "parser.hpp"

#include <charconv>
#include <cstdint>
#include <limits>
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

    // Program -> Function+
    if (isAtEnd()) {
        error("源文件缺少函数声明或定义");
    }
    auto program = std::make_unique<Program>();
    program->location = {peek().line, peek().column};
    while (!isAtEnd()) {
        program->functions.push_back(parseFunction());
    }
    return program;
}


bool Parser::isTypeSpecifier() const {
    return check(TokenKind::KwInt) || check(TokenKind::KwFloat) ||
           check(TokenKind::KwChar) || check(TokenKind::KwConst);
}

Type Parser::parseBaseType() {
    const bool readOnly = match({TokenKind::KwConst});
    const auto& token = advance();
    switch (token.kind) {
        case TokenKind::KwInt:   return {DataType::Int, false, readOnly};
        case TokenKind::KwFloat: return {DataType::Float, false, readOnly};
        case TokenKind::KwChar:  return {DataType::Char, false, readOnly};
        default: errorAt(token, "不支持的数据类型");
    }
}

FunctionDecl Parser::parseFunction() {
    match({TokenKind::KwExtern});
    Type result = parseBaseType();
    result.isPointer = match({TokenKind::Star});
    if (result.isConst && !result.isPointer) {
        error("当前仅支持指针指向 const 类型");
    }
    const auto& name = expect(TokenKind::Identifier, "缺少函数名称");
    expect(TokenKind::LParen, "函数名称后缺少左括号（不支持全局变量）");

    FunctionDecl function{result, name.lexeme, {}, nullptr, {name.line, name.column}};
    if (!match({TokenKind::KwVoid}) && !check(TokenKind::RParen)) {
        do {
            function.parameters.push_back(parseDeclarator(parseBaseType(), true));
        } while (match({TokenKind::Comma}));
    }
    expect(TokenKind::RParen, "函数参数列表缺少右括号");
    if (!match({TokenKind::Semicolon})) {
        function.body = parseBlock();
    }
    return function;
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
    while (isTypeSpecifier()) {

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

VarDecl Parser::parseDeclarator(Type type, bool parameter) {
    type.isPointer = match({TokenKind::Star});
    VarDecl declaration{type, {}, {peek().line, peek().column}};
    if (!parameter || check(TokenKind::Identifier)) {
        declaration.name = expect(TokenKind::Identifier, "变量声明缺少变量名称").lexeme;
    }
    if (match({TokenKind::LBracket})) {
        if (type.isPointer) {
            error("不支持指针数组");
        }
        if (!parameter || !check(TokenKind::RBracket)) {
            const auto& extent = expect(TokenKind::IntegerLiteral, "数组大小必须是正整数字面量");
            auto* begin = extent.lexeme.data();
            auto* end = begin + extent.lexeme.size();
            std::size_t count = 0;
            const auto parsed = std::from_chars(begin, end, count);
            if (parsed.ec != std::errc{} || parsed.ptr != end || count == 0 ||
                count > std::numeric_limits<std::int32_t>::max()) {
                errorAt(extent, "数组大小超出范围");
            }
            if (!parameter) {
                declaration.arraySize = count;
            }
        }
        expect(TokenKind::RBracket, "数组声明缺少右方括号");
        declaration.dataType.isPointer = parameter;
    }
    if (declaration.dataType.isConst && !declaration.dataType.isPointer) {
        error("当前仅支持指针指向 const 类型");
    }
    if (!parameter && match({TokenKind::Assign})) {
        declaration.initializer = parseExpression();
    }
    return declaration;
}

std::vector<VarDecl> Parser::parseDeclaration() {
    const auto type = parseBaseType();
    std::vector<VarDecl> declarations;
    do {
        declarations.push_back(parseDeclarator(type, false));
    } while (match({TokenKind::Comma}));
    expect(TokenKind::Semicolon, "变量声明后缺少分号");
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

    if (check(TokenKind::KwReturn)) {
        return parseReturn();
    }

    if (
        check(TokenKind::Identifier) &&
        peek().lexeme == "write" && peek(1).kind == TokenKind::LParen
    ) {
        return parseWrite();
    }

    return parseExpressionStatement();
}


// 7. 赋值语句

StmtPtr Parser::parseExpressionStatement() {
    auto expression = parseExpression();
    const auto loc = expression->location;
    if (match({TokenKind::Assign})) {
        auto value = parseExpression();
        expect(TokenKind::Semicolon, "赋值语句缺少分号");
        return std::make_unique<AssignStmt>(std::move(expression), std::move(value), loc);
    }
    expect(TokenKind::Semicolon, "表达式语句缺少分号");
    return std::make_unique<ExprStmt>(std::move(expression), loc);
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


StmtPtr Parser::parseReturn() {
    // Return -> return Expression ;
    const Token& keyword = advance();
    if (check(TokenKind::Semicolon)) {
        error("return 缺少返回表达式");
    }
    auto expression = parseExpression();
    expect(TokenKind::Semicolon, "return 语句缺少分号");
    return std::make_unique<ReturnStmt>(
        std::move(expression), SourceLocation{keyword.line, keyword.column}
    );
}


// Normalize a single controlled statement to the same AST as a braced body.
std::unique_ptr<BlockStmt> Parser::parseControlledBlock() {
    if (check(TokenKind::LBrace)) {
        return parseBlock();
    }
    auto block = std::make_unique<BlockStmt>(SourceLocation{peek().line, peek().column});
    if (!match({TokenKind::Semicolon})) {
        block->statements.push_back(parseStatement());
    }
    return block;
}

// 9. IF 语句

StmtPtr Parser::parseIf() {

    // If -> if ( Expression ) Statement (else Statement)?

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

    auto thenBranch = parseControlledBlock();

    std::unique_ptr<BlockStmt> elseBranch;

    if (match({TokenKind::KwElse})) {
        elseBranch = parseControlledBlock();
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

    // While -> while ( Expression ) Statement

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

    auto body = parseControlledBlock();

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
    const auto& token = peek();
    UnaryOp op;
    switch (token.kind) {
        case TokenKind::Minus:     op = UnaryOp::Negate; break;
        case TokenKind::Not:       op = UnaryOp::LogicalNot; break;
        case TokenKind::Ampersand: op = UnaryOp::AddressOf; break;
        case TokenKind::Star:      op = UnaryOp::Dereference; break;
        default: return parsePostfix();
    }
    advance();
    return std::make_unique<UnaryExpr>(op, parseUnary(), SourceLocation{token.line, token.column});
}

ExprPtr Parser::parsePostfix() {
    auto expression = parsePrimary();
    for (;;) {
        if (match({TokenKind::LBracket})) {
            auto index = parseExpression();
            expect(TokenKind::RBracket, "下标表达式缺少右方括号");
            const auto loc = expression->location;
            expression = std::make_unique<SubscriptExpr>(std::move(expression), std::move(index), loc);
        } else if (match({TokenKind::LParen})) {
            const auto* id = dynamic_cast<const IdentifierExpr*>(expression.get());
            if (!id) {
                error("只支持直接调用具名函数");
            }
            std::vector<ExprPtr> arguments;
            if (!check(TokenKind::RParen)) {
                do {
                    arguments.push_back(parseExpression());
                } while (match({TokenKind::Comma}));
            }
            expect(TokenKind::RParen, "函数调用缺少右括号");
            expression = std::make_unique<CallExpr>(id->name, std::move(arguments), id->location);
        } else {
            return expression;
        }
    }
}


// 19. 基本表达式

ExprPtr Parser::parsePrimary() {

    if (
        check(TokenKind::IntegerLiteral) ||
        check(TokenKind::RealLiteral) ||
        check(TokenKind::CharacterLiteral) ||
        check(TokenKind::StringLiteral)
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

            case TokenKind::StringLiteral:
                kind = LiteralKind::String;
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
