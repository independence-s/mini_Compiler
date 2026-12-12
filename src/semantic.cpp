
#include "semantic.hpp"

#include <sstream>

namespace minic {

namespace {

// 1. 类型辅助函数

// ExprType 转字符串
const char* typeName(ExprType type) {

    switch (type) {
        case ExprType::Int:   return "int";
        case ExprType::Float: return "float";
        case ExprType::Char:  return "char";
        case ExprType::Bool:  return "bool";
        case ExprType::Error: return "error";
    }

    return "unknown";
}


// DataType 转 ExprType
ExprType convertType(DataType type) {

    switch (type) {
        case DataType::Int:
            return ExprType::Int;

        case DataType::Float:
            return ExprType::Float;

        case DataType::Char:
            return ExprType::Char;
    }

    return ExprType::Error;
}


// 判断是否为数值类型
bool isNumeric(ExprType type) {

    return type == ExprType::Int ||
           type == ExprType::Float ||
           type == ExprType::Char;
}


// 判断是否为整数类型
bool isIntegral(ExprType type) {

    return type == ExprType::Int ||
           type == ExprType::Char;
}


// 判断是否可以作为条件
// MiniC 允许数值类型和 bool 类型作为条件
bool isConditionType(ExprType type) {

    return isNumeric(type) ||
           type == ExprType::Bool;
}


// 数值类型提升
ExprType promoteNumeric(
    ExprType left,
    ExprType right
) {

    if (left == ExprType::Float ||
        right == ExprType::Float) {

        return ExprType::Float;
    }

    // char 在算术运算中提升为 int
    return ExprType::Int;
}


// 判断赋值是否合法
bool canAssign(
    DataType target,
    ExprType source
) {

    switch (target) {

        case DataType::Int:

            return source == ExprType::Int ||
                   source == ExprType::Char;

        case DataType::Float:

            return source == ExprType::Int ||
                   source == ExprType::Float ||
                   source == ExprType::Char;

        case DataType::Char:

            return source == ExprType::Char;
    }

    return false;
}


// 获取运算符名称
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

} // anonymous namespace


// 2. 错误处理

void SemanticAnalyzer::reportError(
    SourceLocation location,
    const std::string& message
) {

    std::ostringstream out;

    out << "Semantic error at line "
        << location.line
        << ", column "
        << location.column
        << ": "
        << message;

    errors_.push_back(out.str());
}


const std::vector<std::string>&
SemanticAnalyzer::errors() const {

    return errors_;
}


bool SemanticAnalyzer::hasErrors() const {

    return !errors_.empty();
}


// 3. 分析入口

void SemanticAnalyzer::analyze(
    const Program& program
) {

    errors_.clear();

    if (!program.body) {

        reportError(
            program.location,
            "program body is empty"
        );

        return;
    }

    analyzeBlock(*program.body);
}


// 4. 分析代码块

void SemanticAnalyzer::analyzeBlock(
    const BlockStmt& block
) {

    // 进入作用域
    symbolTable_.enterScope();


    // 处理变量声明
    for (const auto& declaration : block.declarations) {

        bool success = symbolTable_.declare(
            declaration.name,
            declaration.dataType,
            declaration.location
        );

        if (!success) {

            reportError(
                declaration.location,
                "variable '" + declaration.name +
                "' has already been declared"
            );
        }
    }


    // 遍历所有语句
    for (const auto& statement : block.statements) {

        analyzeStatement(*statement);
    }


    // 退出作用域
    symbolTable_.exitScope();
}


// 5. 分析语句

void SemanticAnalyzer::analyzeStatement(
    const Stmt& statement
) {
    // 代码块

    if (const auto* node =
        dynamic_cast<const BlockStmt*>(&statement)) {

        analyzeBlock(*node);
        return;
    }


    // 赋值语句
    if (const auto* node =
        dynamic_cast<const AssignStmt*>(&statement)) {

        auto symbol = symbolTable_.lookup(node->name);

        // 先分析右侧表达式，即使左侧变量未声明
        ExprType valueType =
            analyzeExpression(*node->value);

        // 左侧变量未声明
        if (!symbol.has_value()) {

            reportError(
                node->location,
                "undeclared variable '" + node->name + "'"
            );

            return;
        }

        // 右侧表达式本身存在错误，不重复报告类型错误
        if (valueType == ExprType::Error) {
            return;
        }

        // 检查赋值类型兼容性
        if (!canAssign(symbol->type, valueType)) {

            reportError(
                node->location,
                "cannot assign expression of type " +
                std::string(typeName(valueType)) +
                " to variable '" + node->name +
                "' of type " +
                typeName(convertType(symbol->type))
            );
        }

        return;
    }


    // 输出语句
    if (const auto* node =
        dynamic_cast<const WriteStmt*>(&statement)) {

        analyzeExpression(*node->expression);
        return;
    }


    // IF 语句

    if (const auto* node =
        dynamic_cast<const IfStmt*>(&statement)) {

        ExprType conditionType =
            analyzeExpression(*node->condition);

        if (conditionType != ExprType::Error &&
            !isConditionType(conditionType)) {

            reportError(
                node->location,
                "if condition has invalid type"
            );
        }

        if (node->thenBranch) {
            analyzeBlock(*node->thenBranch);
        }

        if (node->elseBranch) {
            analyzeBlock(*node->elseBranch);
        }

        return;
    }


    // WHILE 语句
    if (const auto* node =
        dynamic_cast<const WhileStmt*>(&statement)) {

        ExprType conditionType =
            analyzeExpression(*node->condition);

        if (conditionType != ExprType::Error &&
            !isConditionType(conditionType)) {

            reportError(
                node->location,
                "while condition has invalid type"
            );
        }

        if (node->body) {
            analyzeBlock(*node->body);
        }

        return;
    }


    reportError(
        statement.location,
        "unsupported statement type"
    );
}


// 6. 表达式类型推导
ExprType SemanticAnalyzer::analyzeExpression(
    const Expr& expression
) {

    // 1. 字面量

    if (const auto* node =
        dynamic_cast<const LiteralExpr*>(&expression)) {

        switch (node->kind) {

            case LiteralKind::Integer:
                return ExprType::Int;

            case LiteralKind::Real:
                return ExprType::Float;

            case LiteralKind::Character:
                return ExprType::Char;
        }

        return ExprType::Error;
    }

    // 2. 标识符

    if (const auto* node =
        dynamic_cast<const IdentifierExpr*>(&expression)) {

        auto symbol = symbolTable_.lookup(node->name);

        if (!symbol.has_value()) {

            reportError(
                node->location,
                "undeclared variable '" + node->name + "'"
            );

            return ExprType::Error;
        }

        return convertType(symbol->type);
    }


    // 3. 二元表达式

    if (const auto* node =
        dynamic_cast<const BinaryExpr*>(&expression)) {

        // 递归分析左右子表达式
        ExprType leftType =
            analyzeExpression(*node->left);

        ExprType rightType =
            analyzeExpression(*node->right);

        // 子表达式已经存在错误
        if (leftType == ExprType::Error ||
            rightType == ExprType::Error) {

            return ExprType::Error;
        }


        switch (node->op) {
            // 算术运算

            case BinaryOp::Add:
            case BinaryOp::Sub:
            case BinaryOp::Mul:
            case BinaryOp::Div:

                if (isNumeric(leftType) &&
                    isNumeric(rightType)) {

                    return promoteNumeric(
                        leftType,
                        rightType
                    );
                }

                break;


            // 取模运算
            case BinaryOp::Mod:

                if (isIntegral(leftType) &&
                    isIntegral(rightType)) {

                    return ExprType::Int;
                }

                reportError(
                    node->location,
                    "operator '%' requires integer operands"
                );

                return ExprType::Error;



            // 关系运算

            case BinaryOp::Less:
            case BinaryOp::LessEqual:
            case BinaryOp::Greater:
            case BinaryOp::GreaterEqual:

                if (isNumeric(leftType) &&
                    isNumeric(rightType)) {

                    return ExprType::Bool;
                }

                break;


            // 相等运算

            case BinaryOp::Equal:
            case BinaryOp::NotEqual:

                if (
                    (isNumeric(leftType) &&
                     isNumeric(rightType)) ||
                    (leftType == ExprType::Bool &&
                     rightType == ExprType::Bool)
                ) {

                    return ExprType::Bool;
                }

                break;


            // 逻辑运算
            case BinaryOp::LogicalAnd:
            case BinaryOp::LogicalOr:

                if (isConditionType(leftType) &&
                    isConditionType(rightType)) {

                    return ExprType::Bool;
                }

                reportError(
                    node->location,
                    "logical operator requires scalar operands"
                );

                return ExprType::Error;
        }


        // 运算类型不匹配
        reportError(
            node->location,
            "operator '" +
            std::string(binaryOpName(node->op)) +
            "' cannot be applied to " +
            typeName(leftType) + " and " +
            typeName(rightType)
        );

        return ExprType::Error;
    }


    // 4. 一元表达式

    if (const auto* node =
        dynamic_cast<const UnaryExpr*>(&expression)) {

        ExprType operandType =
            analyzeExpression(*node->operand);


        if (operandType == ExprType::Error) {
            return ExprType::Error;
        }


        // 取负
        if (node->op == UnaryOp::Negate) {

            if (!isNumeric(operandType)) {

                reportError(
                    node->location,
                    "unary '-' requires a numeric operand"
                );

                return ExprType::Error;
            }

            // char 参与算术运算时提升为 int
            if (operandType == ExprType::Char) {
                return ExprType::Int;
            }

            return operandType;
        }


        // 逻辑非
        if (node->op == UnaryOp::LogicalNot) {

            if (!isConditionType(operandType)) {

                reportError(
                    node->location,
                    "operator '!' requires a scalar operand"
                );

                return ExprType::Error;
            }

            return ExprType::Bool;
        }
    }


    reportError(
        expression.location,
        "unsupported expression type"
    );

    return ExprType::Error;
}

} // namespace minic
