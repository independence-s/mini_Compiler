#ifndef MINIC_SEMANTIC_HPP
#define MINIC_SEMANTIC_HPP

#include "ast.hpp"
#include "symbol_table.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace minic {

namespace detail {

// 表达式分析结果。type 是值类别（数组已退化为元素指针），
// isArray 标记标识符原本是否引用数组对象。
struct ExprInfo {
    Type type{DataType::Error, false, false};
    bool isLvalue = false;
    bool isArray = false;
    bool isReadOnlyLvalue = false;
    bool isNullPointerConstant = false;
};

// 当前翻译单元中一个函数的签名。
struct FunctionInfo {
    Type resultType{DataType::Error, false, false};
    std::vector<Type> parameterTypes;
    bool hasDefinition = false;
    SourceLocation declarationLocation;
};

} // namespace detail

class SemanticAnalyzer {

public:

    // 分析整个程序
    void analyze(const Program& program);

    // 获取分析错误
    const std::vector<std::string>& errors() const;

    // 是否存在错误
    bool hasErrors() const;

private:

    SymbolTable symbolTable_;

    std::vector<std::string> errors_;

    // 当前翻译单元的函数签名表（先登记所有原型和定义）
    std::unordered_map<std::string, detail::FunctionInfo> functions_;

    // 正在分析的函数信息
    Type currentReturnType_{DataType::Error, false, false};
    std::string currentFunctionName_;

    //报告错误
    void reportError(SourceLocation location,const std::string& message);

    // 登记函数原型/定义，并检查签名冲突
    void registerFunction(const FunctionDecl& function);

    // 分析一个函数定义（带函数体）
    void analyzeFunction(const FunctionDecl& function);

    // 分析变量声明（含数组与初始化器）
    void analyzeDeclaration(const VarDecl& declaration);

    //分析代码块，返回该块是否可能正常执行到末尾
    // createScope 为 false 时复用当前作用域（用于函数体与参数同层）。
    bool analyzeBlock(const BlockStmt& block, bool createScope = true);

    //分析语句，返回该语句是否可能正常执行到下一条语句
    bool analyzeStatement(const Stmt& statement);

    //分析表达式并且返回类型
    detail::ExprInfo analyzeExpression(const Expr& expression);

};

} // namespace minic

#endif
