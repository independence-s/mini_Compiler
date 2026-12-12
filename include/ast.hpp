
#ifndef MINIC_AST_HPP
#define MINIC_AST_HPP

#include <memory>
#include <string>
#include <vector>
#include <utility>

namespace minic {

// 源代码位置
struct SourceLocation {
    int line = 1;
    int column = 1;
};


// 1. 表达式
class Expr {
public:
    explicit Expr(SourceLocation loc)
        : location(loc) {}

    virtual ~Expr() = default;

    SourceLocation location;
};

using ExprPtr = std::unique_ptr<Expr>;


// 字面量
enum class LiteralKind {
    Integer,
    Real,
    Character
};

class LiteralExpr : public Expr {
public:
    LiteralKind kind;
    std::string value;

    LiteralExpr(
        LiteralKind kind,
        std::string value,
        SourceLocation loc
    ) : Expr(loc),
        kind(kind),
        value(std::move(value)) {}
};


// 标识符
class IdentifierExpr : public Expr {
public:
    std::string name;

    IdentifierExpr(
        std::string name,
        SourceLocation loc
    ) : Expr(loc),
        name(std::move(name)) {}
};


// 二元运算符
enum class BinaryOp {
    Add, Sub,
    Mul, Div, Mod,

    Less, LessEqual,
    Greater, GreaterEqual,

    Equal, NotEqual,

    LogicalAnd,
    LogicalOr
};


// 二元表达式
class BinaryExpr : public Expr {
public:
    BinaryOp op;

    ExprPtr left;
    ExprPtr right;

    BinaryExpr(
        BinaryOp op,
        ExprPtr left,
        ExprPtr right,
        SourceLocation loc
    ) : Expr(loc),
        op(op),
        left(std::move(left)),
        right(std::move(right)) {}
};


// 一元运算符
enum class UnaryOp {
    Negate,
    LogicalNot
};


// 一元表达式
class UnaryExpr : public Expr {
public:
    UnaryOp op;
    ExprPtr operand;

    UnaryExpr(
        UnaryOp op,
        ExprPtr operand,
        SourceLocation loc
    ) : Expr(loc),
        op(op),
        operand(std::move(operand)) {}
};


// 2. 语句
class Stmt {
public:
    explicit Stmt(SourceLocation loc)
        : location(loc) {}

    virtual ~Stmt() = default;

    SourceLocation location;
};

using StmtPtr = std::unique_ptr<Stmt>;


// 数据类型
enum class DataType {
    Int,
    Float,
    Char
};


// 变量声明
struct VarDecl {
    DataType dataType;
    std::string name;
    SourceLocation location;
};


// 代码块
class BlockStmt : public Stmt {
public:
    std::vector<VarDecl> declarations;
    std::vector<StmtPtr> statements;

    explicit BlockStmt(SourceLocation loc)
        : Stmt(loc) {}
};


// 赋值语句
class AssignStmt : public Stmt {
public:
    std::string name;
    ExprPtr value;

    AssignStmt(
        std::string name,
        ExprPtr value,
        SourceLocation loc
    ) : Stmt(loc),
        name(std::move(name)),
        value(std::move(value)) {}
};


// 输出语句
class WriteStmt : public Stmt {
public:
    ExprPtr expression;

    WriteStmt(
        ExprPtr expression,
        SourceLocation loc
    ) : Stmt(loc),
        expression(std::move(expression)) {}
};


// IF 语句
class IfStmt : public Stmt {
public:
    ExprPtr condition;

    std::unique_ptr<BlockStmt> thenBranch;
    std::unique_ptr<BlockStmt> elseBranch;

    IfStmt(
        ExprPtr condition,
        std::unique_ptr<BlockStmt> thenBranch,
        std::unique_ptr<BlockStmt> elseBranch,
        SourceLocation loc
    ) : Stmt(loc),
        condition(std::move(condition)),
        thenBranch(std::move(thenBranch)),
        elseBranch(std::move(elseBranch)) {}
};


// WHILE 语句
class WhileStmt : public Stmt {
public:
    ExprPtr condition;
    std::unique_ptr<BlockStmt> body;

    WhileStmt(
        ExprPtr condition,
        std::unique_ptr<BlockStmt> body,
        SourceLocation loc
    ) : Stmt(loc),
        condition(std::move(condition)),
        body(std::move(body)) {}
};


// 3. 整个程序

class Program {
public:
    SourceLocation location;

    std::unique_ptr<BlockStmt> body;
};

// 4. AST 输出

void astPrint(const Program& program);

} // namespace minic

#endif
