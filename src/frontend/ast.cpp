
#include "ast.hpp"

#include <iostream>

namespace minic {

namespace {

void indent(int level) {
    for (int i = 0; i < level; ++i) {
        std::cout << " ";
    }
}

std::string typeName(Type type) {
    const char* base = "unknown";
    switch (type.base) {
        case DataType::Int:   base = "int"; break;
        case DataType::Float: base = "float"; break;
        case DataType::Char:  base = "char"; break;
        case DataType::Bool:  base = "bool"; break;
        case DataType::Error: break;
    }
    return std::string(type.isConst ? "const " : "") + base + (type.isPointer ? "*" : "");
}

const char* unaryOpName(UnaryOp op) {
    switch (op) {
        case UnaryOp::Negate:      return "-";
        case UnaryOp::LogicalNot:  return "!";
        case UnaryOp::AddressOf:   return "&";
        case UnaryOp::Dereference: return "*";
    }
    return "?";
}

const char* binaryOpName(BinaryOp op) {
    switch (op) {
        case BinaryOp::Add: return "+";
        case BinaryOp::Sub: return "-";
        case BinaryOp::Mul: return "*";
        case BinaryOp::Div: return "/";
        case BinaryOp::Mod: return "%";

        case BinaryOp::Less: return "<";
        case BinaryOp::LessEqual: return "<=";
        case BinaryOp::Greater: return ">";
        case BinaryOp::GreaterEqual: return ">=";

        case BinaryOp::Equal: return "==";
        case BinaryOp::NotEqual: return "!=";

        case BinaryOp::LogicalAnd: return "&&";
        case BinaryOp::LogicalOr: return "||";
    }
    return "?";
}

void printExpr(const Expr& expr, int level) {

    if (auto* node = dynamic_cast<const LiteralExpr*>(&expr)) {

        indent(level);

        switch (node->kind) {
            case LiteralKind::Integer:
                std::cout << "INT ";
                break;

            case LiteralKind::Real:
                std::cout << "REAL ";
                break;

            case LiteralKind::Character:
                std::cout << "CHAR ";
                break;

            case LiteralKind::String:
                std::cout << "STRING ";
                break;
        }

        std::cout << node->value << '\n';
        return;
    }

    if (auto* node = dynamic_cast<const IdentifierExpr*>(&expr)) {

        indent(level);
        std::cout << "IDENT " << node->name << '\n';
        return;
    }

    if (auto* node = dynamic_cast<const CallExpr*>(&expr)) {
        indent(level);
        std::cout << "CALL " << node->callee << '\n';
        for (const auto& argument : node->arguments) {
            printExpr(*argument, level + 2);
        }
        return;
    }

    if (auto* node = dynamic_cast<const SubscriptExpr*>(&expr)) {
        indent(level);
        std::cout << "SUBSCRIPT\n";
        printExpr(*node->base, level + 2);
        printExpr(*node->index, level + 2);
        return;
    }

    if (auto* node = dynamic_cast<const BinaryExpr*>(&expr)) {

        indent(level);

        std::cout << "BINARY "
                  << binaryOpName(node->op)
                  << '\n';

        printExpr(*node->left, level + 2);
        printExpr(*node->right, level + 2);
        return;
    }

    if (auto* node = dynamic_cast<const UnaryExpr*>(&expr)) {

        indent(level);

        std::cout << "UNARY "
                  << unaryOpName(node->op)
                  << '\n';

        printExpr(*node->operand, level + 2);
        return;
    }

    indent(level);
    std::cout << "UNKNOWN EXPR\n";
}


void printBlock(const BlockStmt& block, int level);


void printStmt(const Stmt& stmt, int level) {

    if (auto* node = dynamic_cast<const BlockStmt*>(&stmt)) {

        printBlock(*node, level);
        return;
    }

    if (auto* node = dynamic_cast<const AssignStmt*>(&stmt)) {

        indent(level);
        if (const auto* id = dynamic_cast<const IdentifierExpr*>(node->target.get())) {
            std::cout << "ASSIGN " << id->name << '\n';
        } else {
            std::cout << "ASSIGN\n";
            printExpr(*node->target, level + 2);
        }
        printExpr(*node->value, level + 2);
        return;
    }

    if (auto* node = dynamic_cast<const ExprStmt*>(&stmt)) {
        printExpr(*node->expression, level);
        return;
    }

    if (auto* node = dynamic_cast<const WriteStmt*>(&stmt)) {

        indent(level);
        std::cout << "WRITE\n";

        printExpr(*node->expression, level + 2);
        return;
    }

    if (auto* node = dynamic_cast<const ReturnStmt*>(&stmt)) {
        indent(level);
        std::cout << "RETURN\n";
        printExpr(*node->expression, level + 2);
        return;
    }

    if (auto* node = dynamic_cast<const IfStmt*>(&stmt)) {

        indent(level);
        std::cout << "IF\n";

        indent(level + 2);
        std::cout << "CONDITION:\n";

        printExpr(*node->condition, level + 4);

        indent(level + 2);
        std::cout << "THEN:\n";

        printBlock(*node->thenBranch, level + 4);

        if (node->elseBranch) {

            indent(level + 2);
            std::cout << "ELSE:\n";

            printBlock(*node->elseBranch, level + 4);
        }

        return;
    }

    if (auto* node = dynamic_cast<const WhileStmt*>(&stmt)) {

        indent(level);
        std::cout << "WHILE\n";

        indent(level + 2);
        std::cout << "CONDITION:\n";

        printExpr(*node->condition, level + 4);

        indent(level + 2);
        std::cout << "BODY:\n";

        printBlock(*node->body, level + 4);
        return;
    }

    indent(level);
    std::cout << "UNKNOWN STMT\n";
}


void printBlock(const BlockStmt& block, int level) {

    indent(level);
    std::cout << "BLOCK\n";

    if (!block.declarations.empty()) {

        indent(level + 2);
        std::cout << "DECLARATIONS\n";

        for (const auto& decl : block.declarations) {

            indent(level + 4);

            std::cout << "VAR_DECL "
                      << typeName(decl.dataType)
                      << " "
                      << decl.name;
            if (decl.arraySize) {
                std::cout << '[' << decl.arraySize << ']';
            }
            std::cout << '\n';
            if (decl.initializer) {
                printExpr(*decl.initializer, level + 6);
            }
        }
    }

    if (!block.statements.empty()) {

        indent(level + 2);
        std::cout << "STATEMENTS\n";

        for (const auto& stmt : block.statements) {
            printStmt(*stmt, level + 4);
        }
    }
}

} // anonymous namespace


void astPrint(const Program& program) {

    std::cout << "PROGRAM\n";

    for (const auto& function : program.functions) {
        std::cout << "  " << (function.body ? "FUNCTION " : "PROTOTYPE ")
                  << typeName(function.resultType) << ' ' << function.name << '\n';
        for (const auto& parameter : function.parameters) {
            std::cout << "    PARAM " << typeName(parameter.dataType) << ' ' << parameter.name << '\n';
        }
        if (function.body) {
            printBlock(*function.body, 4);
        }
    }
}

} // namespace minic
