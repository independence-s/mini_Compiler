#include "semantic.hpp"

#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>

namespace minic {

namespace {

// 1. 类型辅助函数

const char* dataTypeName(DataType type) {

    switch (type) {
        case DataType::Int:   return "int";
        case DataType::Float: return "float";
        case DataType::Char:  return "char";
        case DataType::Bool:  return "bool";
        case DataType::Error: return "error";
    }

    return "unknown";
}


std::string typeName(Type type) {

    std::string result;

    if (type.isConst) {
        result += "const ";
    }

    result += dataTypeName(type.base);

    if (type.isPointer) {
        result += "*";
    }

    return result;
}


bool isErrorType(Type type) {

    return type.base == DataType::Error;
}


bool isNumericType(Type type) {

    return !type.isPointer &&
           (type.base == DataType::Int ||
            type.base == DataType::Float ||
            type.base == DataType::Char);
}


bool isIntegralType(Type type) {

    return !type.isPointer &&
           (type.base == DataType::Int ||
            type.base == DataType::Char);
}


// 条件表达式可以是数值、bool 或指针。
bool isConditionType(Type type) {

    return isNumericType(type) ||
           type.base == DataType::Bool ||
           type.isPointer;
}


bool isSupportedBase(DataType type) {

    return type == DataType::Int ||
           type == DataType::Float ||
           type == DataType::Char;
}


// MiniC 不支持 void/bool 对象，也不支持多级指针。
bool isSupportedObjectType(Type type) {

    return isSupportedBase(type.base);
}


Type elementType(Type pointerType) {

    return Type{pointerType.base, false, pointerType.isConst};
}


// 参数在 AST 中通常已经退化；这里也接受带 arraySize 的参数节点。
Type parameterType(const VarDecl& parameter) {

    if (parameter.arraySize > 0) {
        return Type{
            parameter.dataType.base,
            true,
            parameter.dataType.isConst
        };
    }

    return parameter.dataType;
}


bool sameSignature(
    const detail::FunctionInfo& existing,
    Type resultType,
    const std::vector<Type>& parameterTypes
) {

    if (existing.resultType != resultType) {
        return false;
    }

    if (existing.parameterTypes.size() != parameterTypes.size()) {
        return false;
    }

    for (std::size_t i = 0; i < parameterTypes.size(); ++i) {
        if (existing.parameterTypes[i] != parameterTypes[i]) {
            return false;
        }
    }

    return true;
}


// 判断 source 能否赋值/传递/返回给 target。
// 指针只允许同层（单级）指针，并允许 mutable -> const 的限定转换。
bool isAssignable(Type target, const detail::ExprInfo& source) {

    if (isErrorType(target) || isErrorType(source.type)) {
        return false;
    }

    if (target.isPointer) {

        // 空指针常量 0 可以赋给任意指针。
        if (source.isNullPointerConstant) {
            return true;
        }

        if (!source.type.isPointer) {
            return false;
        }

        if (target.base != source.type.base) {
            return false;
        }

        // const 可以被添加，但不能被丢弃。
        if (!target.isConst && source.type.isConst) {
            return false;
        }

        return true;
    }

    if (source.type.isPointer) {
        return false;
    }

    switch (target.base) {

        case DataType::Int:

            return source.type.base == DataType::Int ||
                   source.type.base == DataType::Char;

        case DataType::Float:

            return source.type.base == DataType::Int ||
                   source.type.base == DataType::Float ||
                   source.type.base == DataType::Char;

        case DataType::Char:

            return source.type.base == DataType::Char;

        case DataType::Bool:

            return source.type.base == DataType::Bool;

        case DataType::Error:

            return false;
    }

    return false;
}


// 指针相等比较：基类型相同（忽略 const），或任一侧是整数字面量 0。
bool isPointerComparison(
    const detail::ExprInfo& left,
    const detail::ExprInfo& right
) {

    if (left.type.isPointer && right.isNullPointerConstant) {
        return true;
    }

    if (right.type.isPointer && left.isNullPointerConstant) {
        return true;
    }

    if (left.type.isPointer && right.type.isPointer) {
        return left.type.base == right.type.base;
    }

    return false;
}


bool isZeroIntegerLiteral(const std::string& text) {

    try {
        return std::stoll(text) == 0;
    } catch (...) {
        return false;
    }
}


// while (1) 之类永不退出的简单循环不需要在末尾补 return。
bool isLiteralTrue(const Expr& expression) {

    if (const auto* node = dynamic_cast<const LiteralExpr*>(&expression)) {

        if (node->kind == LiteralKind::Integer) {
            try {
                return std::stoll(node->value) != 0;
            } catch (...) {
                return false;
            }
        }
    }

    return false;
}


Type promoteNumeric(Type left, Type right) {
    return left.base == DataType::Float || right.base == DataType::Float
        ? DataType::Float : DataType::Int;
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


detail::ExprInfo errorInfo() {

    detail::ExprInfo info;
    info.type = Type{DataType::Error, false, false};
    return info;
}


detail::ExprInfo valueInfo(Type type) {

    detail::ExprInfo info;
    info.type = type;
    return info;
}


detail::ExprInfo nullPointerInfo() {

    detail::ExprInfo info;
    info.type = Type{DataType::Int, false, false};
    info.isNullPointerConstant = true;
    return info;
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
    functions_.clear();
    symbolTable_ = SymbolTable{};
    currentReturnType_ = Type{DataType::Error, false, false};
    currentFunctionName_.clear();

    // 先登记本翻译单元中所有原型和定义，使函数可以前向调用。
    for (const auto& function : program.functions) {
        registerFunction(function);
    }

    // 再分析所有函数体。只有 prototype 的函数不进入这里。
    for (const auto& function : program.functions) {

        if (function.body) {
            analyzeFunction(function);
        }
    }
}


// 4. 函数签名登记

void SemanticAnalyzer::registerFunction(
    const FunctionDecl& function
) {

    const std::string& name = function.name;

    if (name.empty()) {
        reportError(function.location, "function name cannot be empty");
        return;
    }

    if (name == "printf" || name == "write") {
        reportError(
            function.location,
            "function name '" + name + "' is reserved"
        );
        // 不登记内建保留名字，避免用户声明覆盖 write/printf 的实现。
        return;
    }

    const Type resultType = function.resultType;

    if (!isSupportedObjectType(resultType)) {
        reportError(
            function.location,
            "function '" + name + "' has unsupported return type '" +
            typeName(resultType) + "'"
        );
    }

    if (name == "main") {

        if (resultType.base != DataType::Int || resultType.isPointer) {
            reportError(
                function.location,
                "main must return int"
            );
        }

        if (!function.parameters.empty()) {
            reportError(
                function.location,
                "main must not take parameters"
            );
        }
    }

    std::vector<Type> parameterTypes;
    parameterTypes.reserve(function.parameters.size());

    std::unordered_set<std::string> parameterNames;

    for (std::size_t i = 0; i < function.parameters.size(); ++i) {

        const VarDecl& parameter = function.parameters[i];

        const Type parameterDeclType = parameterType(parameter);

        if (!isSupportedObjectType(parameterDeclType) ||
            (parameter.arraySize > 0 && parameter.dataType.isPointer)) {

            reportError(
                parameter.location,
                "parameter " + std::to_string(i + 1) +
                " of function '" + name + "' has unsupported type '" +
                typeName(parameterDeclType) + "'"
            );
        }

        parameterTypes.push_back(parameterDeclType);

        if (parameter.name.empty()) {

            if (function.body) {
                reportError(
                    parameter.location,
                    "parameter " + std::to_string(i + 1) +
                    " of function '" + name +
                    "' must be named in a definition"
                );
            }

            continue;
        }

        if (!parameterNames.insert(parameter.name).second) {
            reportError(
                parameter.location,
                "duplicate parameter '" + parameter.name +
                "' in function '" + name + "'"
            );
        }
    }

    auto existing = functions_.find(name);

    if (existing != functions_.end()) {

        if (!sameSignature(existing->second, resultType, parameterTypes)) {

            reportError(
                function.location,
                "conflicting types for function '" + name + "'"
            );

            return;
        }

        if (function.body && existing->second.hasDefinition) {
            reportError(
                function.location,
                "redefinition of function '" + name + "'"
            );

            return;
        }

        if (function.body) {
            existing->second.hasDefinition = true;
        }

        return;
    }

    detail::FunctionInfo info;
    info.resultType = resultType;
    info.parameterTypes = std::move(parameterTypes);
    info.hasDefinition = function.body != nullptr;
    info.declarationLocation = function.location;

    functions_.emplace(name, std::move(info));
}


// 5. 分析函数体

void SemanticAnalyzer::analyzeFunction(
    const FunctionDecl& function
) {

    currentReturnType_ = function.resultType;
    currentFunctionName_ = function.name;

    // 函数参数与函数体最外层声明共享函数作用域。
    symbolTable_.enterScope();

    for (const auto& parameter : function.parameters) {

        if (parameter.name.empty()) {
            continue;
        }

        (void)symbolTable_.declare(
            parameter.name,
            parameterType(parameter),
            0,
            parameter.location
        );
    }

    // 参数与函数体最外层声明属于同一作用域（与 C 一致）；
    // 嵌套块仍会创建新作用域。
    const bool fallsThrough =
        function.body ? analyzeBlock(*function.body, false) : true;

    symbolTable_.exitScope();

    if (function.body &&
        function.name != "main" &&
        fallsThrough) {

        reportError(
            function.location,
            "non-main function '" + function.name +
            "' may reach the end without returning a value"
        );
    }

    currentReturnType_ = Type{DataType::Error, false, false};
    currentFunctionName_.clear();
}


// 6. 分析变量声明

void SemanticAnalyzer::analyzeDeclaration(
    const VarDecl& declaration
) {

    const Type declaredType = declaration.dataType;

    bool typeIsValid = isSupportedObjectType(declaredType);
    bool typeErrorReported = false;

    if (declaration.arraySize > 0) {

        if (declaredType.isPointer) {
            reportError(
                declaration.location,
                "array '" + declaration.name +
                "' of pointers is not supported"
            );
            typeIsValid = false;
            typeErrorReported = true;
        }

        if (!isSupportedBase(declaredType.base)) {
            typeIsValid = false;
        }
    }

    if (!typeIsValid && !typeErrorReported) {
        reportError(
            declaration.location,
            "variable '" + declaration.name +
            "' has unsupported type '" + typeName(declaredType) + "'"
        );
    }

    const bool declared = symbolTable_.declare(
        declaration.name,
        declaredType,
        declaration.arraySize,
        declaration.location
    );

    if (!declared) {
        reportError(
            declaration.location,
            "variable '" + declaration.name +
            "' has already been declared"
        );
    }

    if (!declaration.initializer) {
        return;
    }

    const detail::ExprInfo initializer =
        analyzeExpression(*declaration.initializer);

    if (declaration.arraySize > 0) {

        // 唯一支持的数组初始化是 char 数组由字符串字面量初始化。
        bool charArrayFromString = false;

        if (!declaredType.isPointer &&
            declaredType.base == DataType::Char) {

            if (const auto* literal =
                dynamic_cast<const LiteralExpr*>(
                    declaration.initializer.get())) {

                charArrayFromString =
                    literal->kind == LiteralKind::String;
            }
        }

        if (!charArrayFromString) {
            reportError(
                declaration.location,
                "array '" + declaration.name +
                "' may only be initialized from a string literal"
            );
        }

        return;
    }

    if (typeIsValid &&
        initializer.type.base != DataType::Error &&
        !isAssignable(declaredType, initializer)) {

        reportError(
            declaration.location,
            "cannot initialize variable '" + declaration.name +
            "' of type " + typeName(declaredType) +
            " with expression of type " + typeName(initializer.type)
        );
    }
}


// 7. 分析代码块

bool SemanticAnalyzer::analyzeBlock(
    const BlockStmt& block,
    bool createScope
) {

    // 进入作用域（函数体最外层与参数共享作用域）
    if (createScope) {
        symbolTable_.enterScope();
    }

    // 处理变量声明
    for (const auto& declaration : block.declarations) {
        analyzeDeclaration(declaration);
    }

    bool fallsThrough = true;

    // 遍历所有语句。不可达语句仍会被分析以报告其中的错误，
    // 但不再影响“所有路径都返回”的判断。
    for (const auto& statement : block.statements) {

        const bool statementFallsThrough =
            analyzeStatement(*statement);

        if (fallsThrough) {
            fallsThrough = statementFallsThrough;
        }
    }

    // 退出作用域
    if (createScope) {
        symbolTable_.exitScope();
    }

    return fallsThrough;
}


// 8. 分析语句

bool SemanticAnalyzer::analyzeStatement(
    const Stmt& statement
) {

    // 代码块
    if (const auto* node = dynamic_cast<const BlockStmt*>(&statement)) {
        return analyzeBlock(*node);
    }


    // 赋值语句
    if (const auto* node = dynamic_cast<const AssignStmt*>(&statement)) {

        if (!node->target || !node->value) {

            reportError(
                node->location,
                "malformed assignment statement"
            );

            return true;
        }

        const detail::ExprInfo target =
            analyzeExpression(*node->target);

        const detail::ExprInfo value =
            analyzeExpression(*node->value);

        if (target.type.base == DataType::Error ||
            value.type.base == DataType::Error) {

            return true;
        }

        if (target.isArray) {

            std::string targetName = "array";

            if (const auto* identifier =
                dynamic_cast<const IdentifierExpr*>(node->target.get())) {

                targetName = "array '" + identifier->name + "'";
            }

            reportError(
                node->location,
                "cannot assign to " + targetName
            );

            return true;
        }

        if (!target.isLvalue) {

            reportError(
                node->location,
                "assignment target is not an lvalue"
            );

            return true;
        }

        if (target.isReadOnlyLvalue) {

            reportError(
                node->location,
                "cannot assign to a const lvalue"
            );

            return true;
        }

        if (!isAssignable(target.type, value)) {

            std::string targetDescription;

            if (const auto* identifier =
                dynamic_cast<const IdentifierExpr*>(node->target.get())) {

                targetDescription =
                    "variable '" + identifier->name +
                    "' of type " + typeName(target.type);

            } else {

                targetDescription =
                    "lvalue of type " + typeName(target.type);
            }

            reportError(
                node->location,
                "cannot assign expression of type " +
                typeName(value.type) + " to " + targetDescription
            );
        }

        return true;
    }


    // 表达式语句
    if (const auto* node = dynamic_cast<const ExprStmt*>(&statement)) {

        if (node->expression) {
            analyzeExpression(*node->expression);
        }

        return true;
    }


    // 输出语句
    if (const auto* node = dynamic_cast<const WriteStmt*>(&statement)) {

        if (node->expression) {

            const detail::ExprInfo value =
                analyzeExpression(*node->expression);

            if (value.type.base != DataType::Error &&
                value.type.isPointer) {

                reportError(
                    node->location,
                    "write requires a numeric expression"
                );
            }
        }

        return true;
    }


    // 返回语句
    if (const auto* node = dynamic_cast<const ReturnStmt*>(&statement)) {

        if (!node->expression) {

            reportError(
                node->location,
                "return statement requires an expression"
            );

            return false;
        }

        const detail::ExprInfo value =
            analyzeExpression(*node->expression);

        if (value.type.base != DataType::Error &&
            !isErrorType(currentReturnType_) &&
            !isAssignable(currentReturnType_, value)) {

            if (currentFunctionName_ == "main") {

                reportError(
                    node->location,
                    "cannot return expression of type " +
                    typeName(value.type) + " from int main()"
                );

            } else {

                reportError(
                    node->location,
                    "cannot return expression of type " +
                    typeName(value.type) + " from function '" +
                    currentFunctionName_ + "' returning " +
                    typeName(currentReturnType_)
                );
            }
        }

        return false;
    }


    // IF 语句
    if (const auto* node = dynamic_cast<const IfStmt*>(&statement)) {

        const detail::ExprInfo condition =
            analyzeExpression(*node->condition);

        if (condition.type.base != DataType::Error &&
            !isConditionType(condition.type)) {

            reportError(
                node->location,
                "if condition has invalid type"
            );
        }

        const bool thenFallsThrough =
            node->thenBranch ? analyzeBlock(*node->thenBranch) : true;

        const bool elseFallsThrough =
            node->elseBranch ? analyzeBlock(*node->elseBranch) : true;

        // 只有两个分支都必然返回时，if 语句本身才不落到下一句。
        return thenFallsThrough || elseFallsThrough;
    }


    // WHILE 语句
    if (const auto* node = dynamic_cast<const WhileStmt*>(&statement)) {

        const detail::ExprInfo condition =
            analyzeExpression(*node->condition);

        if (condition.type.base != DataType::Error &&
            !isConditionType(condition.type)) {

            reportError(
                node->location,
                "while condition has invalid type"
            );
        }

        if (node->body) {
            analyzeBlock(*node->body);
        }

        // 保守处理：普通循环可能一次都不执行。字面量真值条件
        // 的循环没有 break 语句，因此不会正常退出。
        if (isLiteralTrue(*node->condition)) {
            return false;
        }

        return true;
    }


    reportError(
        statement.location,
        "unsupported statement type"
    );

    return true;
}


// 9. 表达式类型推导

detail::ExprInfo SemanticAnalyzer::analyzeExpression(
    const Expr& expression
) {

    // 1. 字面量

    if (const auto* node =
        dynamic_cast<const LiteralExpr*>(&expression)) {

        switch (node->kind) {

            case LiteralKind::Integer:

                if (isZeroIntegerLiteral(node->value)) {
                    return nullPointerInfo();
                }

                return valueInfo(Type{DataType::Int, false, false});

            case LiteralKind::Real:
                return valueInfo(Type{DataType::Float, false, false});

            case LiteralKind::Character:
                return valueInfo(Type{DataType::Char, false, false});

            case LiteralKind::String:
                // 字符串字面量是 const char*。
                return valueInfo(Type{DataType::Char, true, true});
        }

        return errorInfo();
    }


    // 2. 标识符

    if (const auto* node =
        dynamic_cast<const IdentifierExpr*>(&expression)) {

        const auto symbol = symbolTable_.lookup(node->name);

        if (!symbol.has_value()) {

            reportError(
                node->location,
                "undeclared variable '" + node->name + "'"
            );

            return errorInfo();
        }

        detail::ExprInfo info;

        if (symbol->arraySize > 0) {

            // 数组在值上下文中退化为指向首元素的指针。
            info.type = Type{
                symbol->dataType.base,
                true,
                symbol->dataType.isConst
            };
            info.isArray = true;
            info.isLvalue = false;

            return info;
        }

        info.type = symbol->dataType;
        info.isLvalue = true;
        info.isReadOnlyLvalue =
            symbol->dataType.isConst && !symbol->dataType.isPointer;

        return info;
    }


    // 3. 函数调用

    if (const auto* node =
        dynamic_cast<const CallExpr*>(&expression)) {

        // A local object shadows a same-named function; no function pointers.
        if (symbolTable_.lookup(node->callee).has_value()) {
            reportError(node->location, "called object '" + node->callee + "' is not a function");
            for (const auto& argument : node->arguments) {
                analyzeExpression(*argument);
            }
            return errorInfo();
        }
        const auto function = functions_.find(node->callee);

        if (function == functions_.end()) {

            reportError(
                node->location,
                "undeclared function '" + node->callee + "'"
            );

            for (const auto& argument : node->arguments) {
                analyzeExpression(*argument);
            }

            return errorInfo();
        }

        const detail::FunctionInfo& info = function->second;

        if (node->arguments.size() != info.parameterTypes.size()) {

            std::ostringstream message;

            message << "function '" << node->callee
                    << "' expects " << info.parameterTypes.size()
                    << " arguments but got " << node->arguments.size();

            reportError(node->location, message.str());
        }

        for (std::size_t i = 0; i < node->arguments.size(); ++i) {

            const detail::ExprInfo argument =
                analyzeExpression(*node->arguments[i]);

            if (i >= info.parameterTypes.size() ||
                argument.type.base == DataType::Error) {

                continue;
            }

            if (!isAssignable(info.parameterTypes[i], argument)) {

                reportError(
                    node->arguments[i]->location,
                    "cannot pass expression of type " +
                    typeName(argument.type) + " as argument " +
                    std::to_string(i + 1) + " of function '" +
                    node->callee + "' (expected " +
                    typeName(info.parameterTypes[i]) + ")"
                );
            }
        }

        return valueInfo(info.resultType);
    }


    // 4. 下标表达式

    if (const auto* node =
        dynamic_cast<const SubscriptExpr*>(&expression)) {

        const detail::ExprInfo base =
            analyzeExpression(*node->base);

        const detail::ExprInfo index =
            analyzeExpression(*node->index);

        if (base.type.base == DataType::Error ||
            index.type.base == DataType::Error) {

            return errorInfo();
        }

        if (!base.type.isPointer) {

            reportError(
                node->location,
                "subscript requires an array or pointer operand"
            );

            return errorInfo();
        }

        if (!isIntegralType(index.type)) {

            reportError(
                node->location,
                "array subscript must be of type int or char"
            );

            return errorInfo();
        }

        detail::ExprInfo result;
        result.type = elementType(base.type);
        result.isLvalue = true;
        result.isReadOnlyLvalue = base.type.isConst;

        return result;
    }


    // 5. 二元表达式

    if (const auto* node =
        dynamic_cast<const BinaryExpr*>(&expression)) {

        const detail::ExprInfo left =
            analyzeExpression(*node->left);

        const detail::ExprInfo right =
            analyzeExpression(*node->right);

        if (left.type.base == DataType::Error ||
            right.type.base == DataType::Error) {

            return errorInfo();
        }

        switch (node->op) {

            // 算术运算
            case BinaryOp::Add:
            case BinaryOp::Sub:

                if (isNumericType(left.type) && isNumericType(right.type)) {
                    return valueInfo(promoteNumeric(left.type, right.type));
                }

                if (left.type.isPointer &&
                    isIntegralType(right.type)) {

                    return valueInfo(left.type);
                }

                if (node->op == BinaryOp::Add &&
                    isIntegralType(left.type) &&
                    right.type.isPointer) {

                    return valueInfo(right.type);
                }

                break;


            case BinaryOp::Mul:
            case BinaryOp::Div:

                if (isNumericType(left.type) && isNumericType(right.type)) {
                    return valueInfo(promoteNumeric(left.type, right.type));
                }

                break;


            // 取模运算
            case BinaryOp::Mod:

                if (isIntegralType(left.type) &&
                    isIntegralType(right.type)) {

                    return valueInfo(Type{DataType::Int, false, false});
                }

                reportError(
                    node->location,
                    "operator '%' requires integer operands"
                );

                return errorInfo();


            // 关系运算
            case BinaryOp::Less:
            case BinaryOp::LessEqual:
            case BinaryOp::Greater:
            case BinaryOp::GreaterEqual:

                if (isNumericType(left.type) &&
                    isNumericType(right.type)) {

                    return valueInfo(Type{DataType::Bool, false, false});
                }

                break;


            // 相等运算
            case BinaryOp::Equal:
            case BinaryOp::NotEqual:

                if ((isNumericType(left.type) &&
                     isNumericType(right.type)) ||
                    (left.type.base == DataType::Bool &&
                     right.type.base == DataType::Bool) ||
                    isPointerComparison(left, right)) {

                    return valueInfo(Type{DataType::Bool, false, false});
                }

                break;


            // 逻辑运算
            case BinaryOp::LogicalAnd:
            case BinaryOp::LogicalOr:

                if (isConditionType(left.type) &&
                    isConditionType(right.type)) {

                    return valueInfo(Type{DataType::Bool, false, false});
                }

                reportError(
                    node->location,
                    "logical operator requires scalar operands"
                );

                return errorInfo();
        }


        // 运算类型不匹配
        reportError(
            node->location,
            "operator '" +
            std::string(binaryOpName(node->op)) +
            "' cannot be applied to " +
            typeName(left.type) + " and " +
            typeName(right.type)
        );

        return errorInfo();
    }


    // 6. 一元表达式

    if (const auto* node =
        dynamic_cast<const UnaryExpr*>(&expression)) {

        const detail::ExprInfo operand =
            analyzeExpression(*node->operand);

        if (operand.type.base == DataType::Error) {
            return errorInfo();
        }


        // 取负
        if (node->op == UnaryOp::Negate) {

            if (!isNumericType(operand.type)) {

                reportError(
                    node->location,
                    "unary '-' requires a numeric operand"
                );

                return errorInfo();
            }

            // char 参与算术运算时提升为 int
            if (operand.type.base == DataType::Char) {
                return valueInfo(Type{DataType::Int, false, false});
            }

            return valueInfo(operand.type);
        }


        // 逻辑非
        if (node->op == UnaryOp::LogicalNot) {

            if (!isConditionType(operand.type)) {

                reportError(
                    node->location,
                    "operator '!' requires a scalar operand"
                );

                return errorInfo();
            }

            return valueInfo(Type{DataType::Bool, false, false});
        }


        // 取地址：只允许非数组、非指针的左值。
        if (node->op == UnaryOp::AddressOf) {

            if (operand.isArray) {

                reportError(
                    node->location,
                    "operator '&' cannot be applied to an array"
                );

                return errorInfo();
            }

            if (operand.type.isPointer) {

                reportError(
                    node->location,
                    "operator '&' cannot be applied to a pointer"
                );

                return errorInfo();
            }

            if (!operand.isLvalue ||
                !isSupportedBase(operand.type.base)) {

                reportError(
                    node->location,
                    "operator '&' requires a non-array, non-pointer lvalue"
                );

                return errorInfo();
            }

            return valueInfo(Type{
                operand.type.base,
                true,
                operand.type.isConst
            });
        }


        // 解引用：操作数必须是指针。
        if (node->op == UnaryOp::Dereference) {

            if (!operand.type.isPointer) {

                reportError(
                    node->location,
                    "operator '*' requires a pointer operand"
                );

                return errorInfo();
            }

            detail::ExprInfo result;
            result.type = elementType(operand.type);
            result.isLvalue = true;
            result.isReadOnlyLvalue = operand.type.isConst;

            return result;
        }
    }


    reportError(
        expression.location,
        "unsupported expression type"
    );

    return errorInfo();
}

} // namespace minic
