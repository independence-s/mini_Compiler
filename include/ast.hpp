
#ifndef MINIC_AST_HPP
#define MINIC_AST_HPP

#include <cstddef>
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
    Character,
    String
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


class CallExpr : public Expr {
public:
    std::string callee;
    std::vector<ExprPtr> arguments;

    CallExpr(std::string name, std::vector<ExprPtr> arguments, SourceLocation loc)
        : Expr(loc), callee(std::move(name)), arguments(std::move(arguments)) {}
};

class SubscriptExpr : public Expr {
public:
    ExprPtr base;
    ExprPtr index;

    SubscriptExpr(ExprPtr base, ExprPtr index, SourceLocation loc)
        : Expr(loc), base(std::move(base)), index(std::move(index)) {}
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
    LogicalNot,
    AddressOf,
    Dereference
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
enum class DataType { Int, Float, Char, Bool, Error };

// Only one level of pointer is modeled. For a pointer, const qualifies its pointee.
struct Type {
    DataType base;
    bool isPointer;
    bool isConst;

    constexpr Type(DataType base = DataType::Int, bool pointer = false, bool readOnly = false)
        : base(base), isPointer(pointer), isConst(readOnly) {}
};

constexpr bool operator==(Type a, Type b) {
    return a.base == b.base && a.isPointer == b.isPointer && a.isConst == b.isConst;
}
constexpr bool operator!=(Type a, Type b) { return !(a == b); }

// An array is a local object with a positive extent; parameters have already decayed.
struct VarDecl {
    Type dataType;
    std::string name;
    SourceLocation location;
    std::size_t arraySize = 0;
    ExprPtr initializer = nullptr;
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
    ExprPtr target;
    ExprPtr value;

    AssignStmt(ExprPtr target, ExprPtr value, SourceLocation loc)
        : Stmt(loc), target(std::move(target)), value(std::move(value)) {}
};

class ExprStmt : public Stmt {
public:
    ExprPtr expression;

    ExprStmt(ExprPtr expression, SourceLocation loc)
        : Stmt(loc), expression(std::move(expression)) {}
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


// 返回语句
class ReturnStmt : public Stmt {
public:
    ExprPtr expression;

    ReturnStmt(ExprPtr expression, SourceLocation loc)
        : Stmt(loc), expression(std::move(expression)) {}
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


struct FunctionDecl {
    Type resultType;
    std::string name;
    std::vector<VarDecl> parameters;
    std::unique_ptr<BlockStmt> body; // null for a prototype
    SourceLocation location;
};

// 3. 一个翻译单元
class Program {
public:
    SourceLocation location;
    std::vector<FunctionDecl> functions;
};

// 4. AST 输出

void astPrint(const Program& program);

} // namespace minic

#endif
