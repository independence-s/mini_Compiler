
#include "ast.hpp"

#include <iostream>

namespace minic {

namespace {

void indent(int level) {
    for (int i = 0; i < level; ++i) {
        std::cout << " ";
    }
}

const char* typeName(DataType type) {
    switch (type) {
        case DataType::Int:   return "int";
        case DataType::Float: return "float";
        case DataType::Char:  return "char";
    }
    return "unknown";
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
        }

        std::cout << node->value << '\n';
        return;
    }

    if (auto* node = dynamic_cast<const IdentifierExpr*>(&expr)) {

        indent(level);
        std::cout << "IDENT " << node->name << '\n';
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
                  << (node->op == UnaryOp::Negate? "-": "!")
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
        std::cout << "ASSIGN " << node->name << '\n';

        printExpr(*node->value, level + 2);
        return;
    }

    if (auto* node = dynamic_cast<const WriteStmt*>(&stmt)) {

        indent(level);
        std::cout << "WRITE\n";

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
                      << decl.name
                      << '\n';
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

    if (program.body) {
        printBlock(*program.body, 2);
    }
}

} // namespace minic
