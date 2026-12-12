#ifndef MINIC_SEMANTIC_HPP
#define MINIC_SEMANTIC_HPP

#include "ast.hpp"
#include "symbol_table.hpp"

#include <string>
#include <vector>

namespace minic {

// 表达式的语义类型
enum class ExprType {
    Int,
    Float,
    Char,
    Bool,
    Error
};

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

    //报告错误
    void reportError(SourceLocation location,const std::string& message);

    //分析代码块
    void analyzeBlock(const BlockStmt& block);

    //分析语句
    void analyzeStatement(const Stmt& statement);

    //分析表达式并且返回类型
    ExprType analyzeExpression(const Expr& expression);

};

} // namespace minic

#endif