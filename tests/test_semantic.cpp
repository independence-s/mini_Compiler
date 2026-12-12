
#include "semantic.hpp"

#include <cassert>
#include <iostream>
#include <memory>
#include <string>

using namespace minic;


// 测试辅助函数
ExprPtr makeInt(const std::string& value, SourceLocation loc) {
    return std::make_unique<LiteralExpr>(
        LiteralKind::Integer, value, loc
    );
}

ExprPtr makeReal(const std::string& value, SourceLocation loc) {
    return std::make_unique<LiteralExpr>(
        LiteralKind::Real, value, loc
    );
}

ExprPtr makeId(const std::string& name, SourceLocation loc) {
    return std::make_unique<IdentifierExpr>(name, loc);
}


int main() {

    SemanticAnalyzer analyzer;


    // =================================
    // Test 1: 正常程序
    // =================================

    Program valid;

    valid.body = std::make_unique<BlockStmt>(
        SourceLocation{1, 1}
    );

    valid.body->declarations.push_back({
        DataType::Int, "a", {2, 5}
    });

    valid.body->declarations.push_back({
        DataType::Float, "b", {3, 5}
    });

    // a = 10;
    valid.body->statements.push_back(
        std::make_unique<AssignStmt>(
            "a",
            makeInt("10", {4, 9}),
            SourceLocation{4, 5}
        )
    );

    // b = a + 2.5;
    valid.body->statements.push_back(
        std::make_unique<AssignStmt>(
            "b",
            std::make_unique<BinaryExpr>(
                BinaryOp::Add,
                makeId("a", {5, 9}),
                makeReal("2.5", {5, 13}),
                SourceLocation{5, 11}
            ),
            SourceLocation{5, 5}
        )
    );

    // write(b);
    valid.body->statements.push_back(
        std::make_unique<WriteStmt>(
            makeId("b", {6, 11}),
            SourceLocation{6, 5}
        )
    );

    analyzer.analyze(valid);

    assert(!analyzer.hasErrors());

    std::cout << "[PASS] Valid program\n";


    // =================================
    // Test 2: 重复声明
    // =================================

    Program duplicate;

    duplicate.body = std::make_unique<BlockStmt>(
        SourceLocation{1, 1}
    );

    duplicate.body->declarations.push_back({
        DataType::Int, "a", {2, 5}
    });

    duplicate.body->declarations.push_back({
        DataType::Float, "a", {3, 5}
    });

    analyzer.analyze(duplicate);

    assert(analyzer.errors().size() == 1);

    std::cout << "[PASS] Duplicate declaration\n";


    // =================================
    // Test 3: 未声明变量
    // =================================

    Program undeclared;

    undeclared.body = std::make_unique<BlockStmt>(
        SourceLocation{1, 1}
    );

    undeclared.body->declarations.push_back({
        DataType::Int, "a", {2, 5}
    });

    // b = a + 20;
    undeclared.body->statements.push_back(
        std::make_unique<AssignStmt>(
            "b",
            std::make_unique<BinaryExpr>(
                BinaryOp::Add,
                makeId("a", {4, 9}),
                makeInt("20", {4, 13}),
                SourceLocation{4, 11}
            ),
            SourceLocation{4, 5}
        )
    );

    analyzer.analyze(undeclared);

    assert(analyzer.errors().size() == 1);

    std::cout << "[PASS] Undeclared variable\n";


    // =================================
    // Test 4: 不兼容的赋值
    // =================================

    Program typeMismatch;

    typeMismatch.body = std::make_unique<BlockStmt>(
        SourceLocation{1, 1}
    );

    typeMismatch.body->declarations.push_back({
        DataType::Int, "a", {2, 5}
    });

    // a = 2.5; 不允许 float -> int
    typeMismatch.body->statements.push_back(
        std::make_unique<AssignStmt>(
            "a",
            makeReal("2.5", {3, 9}),
            SourceLocation{3, 5}
        )
    );

    analyzer.analyze(typeMismatch);

    assert(analyzer.errors().size() == 1);

    std::cout << "[PASS] Assignment type mismatch\n";


    // =================================
    // Test 5: 非法取模运算
    // =================================

    Program invalidModulo;

    invalidModulo.body = std::make_unique<BlockStmt>(
        SourceLocation{1, 1}
    );

    invalidModulo.body->declarations.push_back({
        DataType::Int, "a", {2, 5}
    });

    // a = 5.5 % 2;
    invalidModulo.body->statements.push_back(
        std::make_unique<AssignStmt>(
            "a",
            std::make_unique<BinaryExpr>(
                BinaryOp::Mod,
                makeReal("5.5", {3, 9}),
                makeInt("2", {3, 16}),
                SourceLocation{3, 13}
            ),
            SourceLocation{3, 5}
        )
    );

    analyzer.analyze(invalidModulo);

    assert(analyzer.errors().size() == 1);

    std::cout << "[PASS] Invalid modulo operands\n";


    std::cout << "\nAll Semantic tests passed!\n";

    return 0;
}
