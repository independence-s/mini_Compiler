#include "semantic.hpp"

#include <cassert>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace minic;


// =================================
// 测试辅助函数
// =================================

namespace {

SourceLocation loc(int line = 1, int column = 1) {
    return SourceLocation{line, column};
}

Type intType()   { return Type{DataType::Int, false, false}; }
Type floatType() { return Type{DataType::Float, false, false}; }
Type charType()  { return Type{DataType::Char, false, false}; }

Type pointerTo(Type pointee, bool pointeeIsConst = false) {
    return Type{pointee.base, true, pointeeIsConst};
}


VarDecl makeVar(
    Type type,
    std::string name,
    std::size_t arraySize = 0,
    ExprPtr initializer = nullptr,
    SourceLocation location = SourceLocation{1, 1}
) {
    VarDecl declaration;
    declaration.dataType = type;
    declaration.name = std::move(name);
    declaration.location = location;
    declaration.arraySize = arraySize;
    declaration.initializer = std::move(initializer);
    return declaration;
}


FunctionDecl makeFunction(
    Type resultType,
    std::string name,
    std::vector<VarDecl> parameters,
    std::unique_ptr<BlockStmt> body,
    SourceLocation location = SourceLocation{1, 1}
) {
    FunctionDecl function;
    function.resultType = resultType;
    function.name = std::move(name);
    function.parameters = std::move(parameters);
    function.body = std::move(body);
    function.location = location;
    return function;
}


std::unique_ptr<BlockStmt> makeBlock(SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<BlockStmt>(location);
}


Program makeProgram() {
    Program program;
    program.location = loc();
    return program;
}


ExprPtr intLiteral(long long value, SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<LiteralExpr>(
        LiteralKind::Integer,
        std::to_string(value),
        location
    );
}

ExprPtr realLiteral(const std::string& value, SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<LiteralExpr>(
        LiteralKind::Real,
        value,
        location
    );
}

ExprPtr charLiteral(const std::string& value, SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<LiteralExpr>(
        LiteralKind::Character,
        value,
        location
    );
}

ExprPtr stringLiteral(const std::string& value, SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<LiteralExpr>(
        LiteralKind::String,
        value,
        location
    );
}

ExprPtr makeId(const std::string& name, SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<IdentifierExpr>(name, location);
}

ExprPtr binary(
    BinaryOp op,
    ExprPtr left,
    ExprPtr right,
    SourceLocation location = SourceLocation{1, 1}
) {
    return std::make_unique<BinaryExpr>(
        op,
        std::move(left),
        std::move(right),
        location
    );
}

ExprPtr unary(
    UnaryOp op,
    ExprPtr operand,
    SourceLocation location = SourceLocation{1, 1}
) {
    return std::make_unique<UnaryExpr>(op, std::move(operand), location);
}

ExprPtr subscript(
    ExprPtr base,
    ExprPtr index,
    SourceLocation location = SourceLocation{1, 1}
) {
    return std::make_unique<SubscriptExpr>(
        std::move(base),
        std::move(index),
        location
    );
}

ExprPtr call0(const std::string& callee, SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<CallExpr>(
        callee,
        std::vector<ExprPtr>{},
        location
    );
}

ExprPtr call1(
    const std::string& callee,
    ExprPtr argument,
    SourceLocation location = SourceLocation{1, 1}
) {
    std::vector<ExprPtr> arguments;
    arguments.push_back(std::move(argument));
    return std::make_unique<CallExpr>(
        callee,
        std::move(arguments),
        location
    );
}

ExprPtr call2(
    const std::string& callee,
    ExprPtr first,
    ExprPtr second,
    SourceLocation location = SourceLocation{1, 1}
) {
    std::vector<ExprPtr> arguments;
    arguments.push_back(std::move(first));
    arguments.push_back(std::move(second));
    return std::make_unique<CallExpr>(
        callee,
        std::move(arguments),
        location
    );
}


StmtPtr assign(
    ExprPtr target,
    ExprPtr value,
    SourceLocation location = SourceLocation{1, 1}
) {
    return std::make_unique<AssignStmt>(
        std::move(target),
        std::move(value),
        location
    );
}

StmtPtr exprStmt(ExprPtr expression, SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<ExprStmt>(std::move(expression), location);
}

StmtPtr writeStmt(ExprPtr expression, SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<WriteStmt>(std::move(expression), location);
}

StmtPtr returnStmt(ExprPtr expression, SourceLocation location = SourceLocation{1, 1}) {
    return std::make_unique<ReturnStmt>(std::move(expression), location);
}

StmtPtr ifStmt(
    ExprPtr condition,
    std::unique_ptr<BlockStmt> thenBranch,
    std::unique_ptr<BlockStmt> elseBranch = nullptr,
    SourceLocation location = SourceLocation{1, 1}
) {
    return std::make_unique<IfStmt>(
        std::move(condition),
        std::move(thenBranch),
        std::move(elseBranch),
        location
    );
}

StmtPtr whileStmt(
    ExprPtr condition,
    std::unique_ptr<BlockStmt> body,
    SourceLocation location = SourceLocation{1, 1}
) {
    return std::make_unique<WhileStmt>(
        std::move(condition),
        std::move(body),
        location
    );
}


std::vector<std::string> analyzeProgram(const Program& program) {
    SemanticAnalyzer analyzer;
    analyzer.analyze(program);
    return analyzer.errors();
}


void expectNoErrors(
    const Program& program,
    const std::string& testName
) {
    const auto errors = analyzeProgram(program);

    if (!errors.empty()) {
        std::cerr << "[FAIL] " << testName << "\n";
        for (const auto& error : errors) {
            std::cerr << "  " << error << '\n';
        }
        assert(false);
    }

    std::cout << "[PASS] " << testName << '\n';
}


void expectErrorCount(
    const Program& program,
    std::size_t expected,
    const std::string& testName
) {
    const auto errors = analyzeProgram(program);

    if (errors.size() != expected) {
        std::cerr << "[FAIL] " << testName
                  << ": expected " << expected
                  << " error(s), got " << errors.size() << "\n";
        for (const auto& error : errors) {
            std::cerr << "  " << error << '\n';
        }
        assert(false);
    }

    std::cout << "[PASS] " << testName << '\n';
}


void expectErrorContaining(
    const Program& program,
    const std::string& text,
    const std::string& testName
) {
    const auto errors = analyzeProgram(program);

    for (const auto& error : errors) {
        if (error.find(text) != std::string::npos) {
            std::cout << "[PASS] " << testName << '\n';
            return;
        }
    }

    std::cerr << "[FAIL] " << testName
              << ": no error containing '" << text << "'\n";
    for (const auto& error : errors) {
        std::cerr << "  " << error << '\n';
    }
    assert(false);
}


// =================================
// 测试用例
// =================================

// 原 Test 1：包含标量、数组、指针、字符串、函数调用和嵌套控制流的正常程序。
void testValidProgram() {
    Program program = makeProgram();

    // int add(int, int);
    std::vector<VarDecl> prototypeParameters;
    prototypeParameters.push_back(makeVar(intType(), ""));
    prototypeParameters.push_back(makeVar(intType(), ""));
    program.functions.push_back(makeFunction(
        intType(),
        "add",
        std::move(prototypeParameters),
        nullptr
    ));

    // int add(int x, int y) { return x + y; }
    auto addBody = makeBlock();
    addBody->statements.push_back(returnStmt(binary(
        BinaryOp::Add,
        makeId("x"),
        makeId("y")
    )));

    std::vector<VarDecl> addParameters;
    addParameters.push_back(makeVar(intType(), "x"));
    addParameters.push_back(makeVar(intType(), "y"));
    program.functions.push_back(makeFunction(
        intType(),
        "add",
        std::move(addParameters),
        std::move(addBody)
    ));

    auto mainBody = makeBlock();

    mainBody->declarations.push_back(makeVar(intType(), "a"));
    mainBody->declarations.push_back(makeVar(floatType(), "b"));
    mainBody->declarations.push_back(makeVar(intType(), "arr", 3));
    mainBody->declarations.push_back(makeVar(pointerTo(intType()), "p"));
    mainBody->declarations.push_back(makeVar(
        pointerTo(charType(), true),
        "s",
        0,
        stringLiteral("hello")
    ));

    // a = 10;
    mainBody->statements.push_back(assign(makeId("a"), intLiteral(10)));

    // b = a + 2.5;
    mainBody->statements.push_back(assign(
        makeId("b"),
        binary(BinaryOp::Add, makeId("a"), realLiteral("2.5"))
    ));

    // arr[0] = a;
    mainBody->statements.push_back(assign(
        subscript(makeId("arr"), intLiteral(0)),
        makeId("a")
    ));

    // p = &a;
    mainBody->statements.push_back(assign(
        makeId("p"),
        unary(UnaryOp::AddressOf, makeId("a"))
    ));

    // *p = a;
    mainBody->statements.push_back(assign(
        unary(UnaryOp::Dereference, makeId("p")),
        makeId("a")
    ));

    // a = arr[1];
    mainBody->statements.push_back(assign(
        makeId("a"),
        subscript(makeId("arr"), intLiteral(1))
    ));

    // s = "bye";
    mainBody->statements.push_back(assign(
        makeId("s"),
        stringLiteral("bye")
    ));

    // p = 0;
    mainBody->statements.push_back(assign(makeId("p"), intLiteral(0)));

    // if (p) { a = add(a, arr[0]); } else { a = 0; }
    auto thenBranch = makeBlock();
    thenBranch->statements.push_back(assign(
        makeId("a"),
        call2("add", makeId("a"), subscript(makeId("arr"), intLiteral(0)))
    ));

    auto elseBranch = makeBlock();
    elseBranch->statements.push_back(assign(makeId("a"), intLiteral(0)));

    mainBody->statements.push_back(ifStmt(
        makeId("p"),
        std::move(thenBranch),
        std::move(elseBranch)
    ));

    // while (a < 100) { a = a + 1; }
    auto whileBody = makeBlock();
    whileBody->statements.push_back(assign(
        makeId("a"),
        binary(BinaryOp::Add, makeId("a"), intLiteral(1))
    ));

    mainBody->statements.push_back(whileStmt(
        binary(BinaryOp::Less, makeId("a"), intLiteral(100)),
        std::move(whileBody)
    ));

    mainBody->statements.push_back(writeStmt(makeId("b")));
    mainBody->statements.push_back(exprStmt(call2("add", intLiteral(1), intLiteral(2))));

    program.functions.push_back(makeFunction(
        intType(),
        "main",
        {},
        std::move(mainBody)
    ));

    expectNoErrors(program, "Valid program");
}


// 原 Test 2：同一作用域重复声明。
void testDuplicateDeclaration() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "a"));
    body->declarations.push_back(makeVar(floatType(), "a"));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 1, "Duplicate declaration");
}


// 原 Test 3：使用未声明变量。
void testUndeclaredVariable() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "a"));

    // b = a + 20;
    body->statements.push_back(assign(
        makeId("b"),
        binary(BinaryOp::Add, makeId("a"), intLiteral(20))
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 1, "Undeclared variable");
}


// 原 Test 4：float -> int 赋值不兼容。
void testAssignmentTypeMismatch() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "a"));

    // a = 2.5;
    body->statements.push_back(assign(makeId("a"), realLiteral("2.5")));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 1, "Assignment type mismatch");
}


// 原 Test 5：取模运算不接受 float。
void testInvalidModulo() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "a"));

    // a = 5.5 % 2;
    body->statements.push_back(assign(
        makeId("a"),
        binary(BinaryOp::Mod, realLiteral("5.5"), intLiteral(2))
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 1, "Invalid modulo operands");
}


// 原型和定义签名一致，允许先调用后定义。
void testPrototypeThenDefinition() {
    Program program = makeProgram();

    std::vector<VarDecl> prototypeParameters;
    prototypeParameters.push_back(makeVar(intType(), ""));
    program.functions.push_back(makeFunction(
        intType(), "identity", std::move(prototypeParameters), nullptr
    ));

    auto identityBody = makeBlock();
    identityBody->statements.push_back(returnStmt(makeId("x")));

    std::vector<VarDecl> definitionParameters;
    definitionParameters.push_back(makeVar(intType(), "x"));
    program.functions.push_back(makeFunction(
        intType(), "identity", std::move(definitionParameters), std::move(identityBody)
    ));

    auto mainBody = makeBlock();
    mainBody->declarations.push_back(makeVar(intType(), "a"));
    mainBody->statements.push_back(assign(
        makeId("a"),
        call1("identity", intLiteral(7))
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(mainBody)
    ));

    expectNoErrors(program, "Prototype then compatible definition");
}


void testConflictingPrototypes() {
    Program program = makeProgram();

    std::vector<VarDecl> firstParameters;
    firstParameters.push_back(makeVar(intType(), ""));
    program.functions.push_back(makeFunction(
        intType(), "f", std::move(firstParameters), nullptr
    ));

    std::vector<VarDecl> secondParameters;
    secondParameters.push_back(makeVar(intType(), ""));
    program.functions.push_back(makeFunction(
        floatType(), "f", std::move(secondParameters), nullptr
    ));

    expectErrorContaining(program, "conflicting types", "Conflicting prototypes");
}


void testDuplicateDefinition() {
    Program program = makeProgram();

    auto firstBody = makeBlock();
    firstBody->statements.push_back(returnStmt(intLiteral(1)));
    program.functions.push_back(makeFunction(
        intType(), "f", {}, std::move(firstBody)
    ));

    auto secondBody = makeBlock();
    secondBody->statements.push_back(returnStmt(intLiteral(2)));
    program.functions.push_back(makeFunction(
        intType(), "f", {}, std::move(secondBody)
    ));

    expectErrorContaining(program, "redefinition of function", "Duplicate definition");
}


void testUnnamedParameterInDefinition() {
    Program program = makeProgram();

    std::vector<VarDecl> parameters;
    parameters.push_back(makeVar(intType(), ""));

    auto body = makeBlock();
    body->statements.push_back(returnStmt(intLiteral(0)));

    program.functions.push_back(makeFunction(
        intType(), "f", std::move(parameters), std::move(body)
    ));

    expectErrorContaining(program, "must be named", "Unnamed parameter in definition");
}


void testDuplicateParameters() {
    Program program = makeProgram();

    std::vector<VarDecl> parameters;
    parameters.push_back(makeVar(intType(), "x"));
    parameters.push_back(makeVar(intType(), "x"));

    auto body = makeBlock();
    body->statements.push_back(returnStmt(intLiteral(0)));

    program.functions.push_back(makeFunction(
        intType(), "f", std::move(parameters), std::move(body)
    ));

    expectErrorCount(program, 1, "Duplicate parameters");
}


void testMainSignature() {
    {
        Program program = makeProgram();
        auto body = makeBlock();

        program.functions.push_back(makeFunction(
            floatType(), "main", {}, std::move(body)
        ));

        expectErrorCount(program, 1, "main must return int");
    }

    {
        Program program = makeProgram();
        std::vector<VarDecl> parameters;
        parameters.push_back(makeVar(intType(), "arg"));

        auto body = makeBlock();

        program.functions.push_back(makeFunction(
            intType(), "main", std::move(parameters), std::move(body)
        ));

        expectErrorCount(program, 1, "main must have no parameters");
    }
}


void testMissingMainIsAllowed() {
    Program program = makeProgram();

    auto body = makeBlock();
    body->statements.push_back(returnStmt(intLiteral(0)));

    program.functions.push_back(makeFunction(
        intType(), "helper", {}, std::move(body)
    ));

    expectNoErrors(program, "Absent main is allowed");
}


void testNonMainMustReturn() {
    {
        Program program = makeProgram();
        std::vector<VarDecl> parameters;
        parameters.push_back(makeVar(intType(), "x"));

        auto body = makeBlock();

        auto thenBranch = makeBlock();
        thenBranch->statements.push_back(returnStmt(intLiteral(1)));

        body->statements.push_back(ifStmt(makeId("x"), std::move(thenBranch)));

        program.functions.push_back(makeFunction(
            intType(), "f", std::move(parameters), std::move(body)
        ));

        expectErrorCount(program, 1, "Non-main function missing return");
    }

    {
        Program program = makeProgram();
        std::vector<VarDecl> parameters;
        parameters.push_back(makeVar(intType(), "x"));

        auto body = makeBlock();
        auto thenBranch = makeBlock();
        thenBranch->statements.push_back(returnStmt(intLiteral(1)));
        auto elseBranch = makeBlock();
        elseBranch->statements.push_back(returnStmt(intLiteral(2)));

        body->statements.push_back(ifStmt(
            makeId("x"),
            std::move(thenBranch),
            std::move(elseBranch)
        ));

        program.functions.push_back(makeFunction(
            intType(), "f", std::move(parameters), std::move(body)
        ));

        expectNoErrors(program, "Both if branches return");
    }

    {
        Program program = makeProgram();
        auto body = makeBlock();
        auto loopBody = makeBlock();

        body->statements.push_back(whileStmt(intLiteral(1), std::move(loopBody)));

        program.functions.push_back(makeFunction(
            intType(), "f", {}, std::move(body)
        ));

        expectNoErrors(program, "Literal-true loop does not need return");
    }
}


void testReservedNames() {
    Program program = makeProgram();

    auto printfBody = makeBlock();
    printfBody->statements.push_back(returnStmt(intLiteral(0)));
    program.functions.push_back(makeFunction(
        intType(), "printf", {}, std::move(printfBody)
    ));

    auto writeBody = makeBlock();
    writeBody->statements.push_back(returnStmt(intLiteral(0)));
    program.functions.push_back(makeFunction(
        intType(), "write", {}, std::move(writeBody)
    ));

    expectErrorCount(program, 2, "Reserved printf/write names");
}


void testPointerConstConversions() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "x"));
    body->declarations.push_back(makeVar(pointerTo(intType()), "p"));
    body->declarations.push_back(makeVar(pointerTo(intType(), true), "cp"));

    // p = &x;
    body->statements.push_back(assign(
        makeId("p"),
        unary(UnaryOp::AddressOf, makeId("x"))
    ));

    // cp = p;  mutable -> const is allowed
    body->statements.push_back(assign(makeId("cp"), makeId("p")));

    // p = cp;  dropping const is rejected
    body->statements.push_back(assign(makeId("p"), makeId("cp")));

    // cp = 0;  null pointer constant is allowed
    body->statements.push_back(assign(makeId("cp"), intLiteral(0)));

    // p = 1;  arbitrary integer is not a null pointer constant
    body->statements.push_back(assign(makeId("p"), intLiteral(1)));

    // *cp = 5;  const pointee cannot be written
    body->statements.push_back(assign(
        unary(UnaryOp::Dereference, makeId("cp")),
        intLiteral(5)
    ));

    // *p = 5;  writable pointee
    body->statements.push_back(assign(
        unary(UnaryOp::Dereference, makeId("p")),
        intLiteral(5)
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 3, "Pointer const conversions and writes");
}


void testAddressAndDereferenceRules() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "x"));
    body->declarations.push_back(makeVar(pointerTo(intType()), "p"));
    body->declarations.push_back(makeVar(intType(), "arr", 3));

    body->statements.push_back(assign(
        makeId("p"),
        unary(UnaryOp::AddressOf, makeId("x"))
    ));
    body->statements.push_back(assign(
        makeId("x"),
        unary(UnaryOp::Dereference, makeId("p"))
    ));

    // &pointer is not allowed.
    body->statements.push_back(assign(
        makeId("p"),
        unary(UnaryOp::AddressOf, makeId("p"))
    ));

    // &array is not allowed.
    body->statements.push_back(assign(
        makeId("p"),
        unary(UnaryOp::AddressOf, makeId("arr"))
    ));

    // *int is not allowed.
    body->statements.push_back(assign(
        makeId("x"),
        unary(UnaryOp::Dereference, makeId("x"))
    ));

    // int = int* is not allowed.
    body->statements.push_back(assign(
        makeId("x"),
        unary(UnaryOp::AddressOf, makeId("x"))
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 4, "Address/dereference rules");
}


void testSubscriptRules() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "arr", 3));
    body->declarations.push_back(makeVar(pointerTo(intType()), "p"));
    body->declarations.push_back(makeVar(floatType(), "f"));

    // arr[0] = 1;
    body->statements.push_back(assign(
        subscript(makeId("arr"), intLiteral(0)),
        intLiteral(1)
    ));

    // p = arr;  array decays to pointer
    body->statements.push_back(assign(makeId("p"), makeId("arr")));

    // p[1] = arr[2];
    body->statements.push_back(assign(
        subscript(makeId("p"), intLiteral(1)),
        subscript(makeId("arr"), intLiteral(2))
    ));

    // arr[f] = 1;  float subscript is invalid
    body->statements.push_back(assign(
        subscript(makeId("arr"), makeId("f")),
        intLiteral(1)
    ));

    // f = arr[0];  int -> float is allowed
    body->statements.push_back(assign(
        makeId("f"),
        subscript(makeId("arr"), intLiteral(0))
    ));

    // arr = p;  arrays cannot be assigned
    body->statements.push_back(assign(makeId("arr"), makeId("p")));

    // p = &arr[0];
    body->statements.push_back(assign(
        makeId("p"),
        unary(UnaryOp::AddressOf, subscript(makeId("arr"), intLiteral(0)))
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 2, "Subscript rules");
}


void testPointerArithmeticAndComparisons() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "a"));
    body->declarations.push_back(makeVar(pointerTo(intType()), "p"));
    body->declarations.push_back(makeVar(pointerTo(intType()), "q"));
    body->declarations.push_back(makeVar(pointerTo(charType()), "c"));

    body->statements.push_back(assign(
        makeId("p"),
        unary(UnaryOp::AddressOf, makeId("a"))
    ));

    body->statements.push_back(assign(
        makeId("p"),
        binary(BinaryOp::Add, makeId("p"), intLiteral(1))
    ));

    body->statements.push_back(assign(
        makeId("p"),
        binary(BinaryOp::Add, intLiteral(1), makeId("p"))
    ));

    body->statements.push_back(assign(
        makeId("p"),
        binary(BinaryOp::Sub, makeId("p"), intLiteral(1))
    ));

    body->statements.push_back(assign(
        makeId("a"),
        unary(UnaryOp::Dereference, binary(
            BinaryOp::Add,
            makeId("p"),
            intLiteral(1)
        ))
    ));

    auto makeBranch = [](long long value) {
        auto branch = makeBlock();
        branch->statements.push_back(assign(makeId("a"), intLiteral(value)));
        return branch;
    };

    body->statements.push_back(ifStmt(
        binary(BinaryOp::Equal, makeId("p"), makeId("q")),
        makeBranch(1)
    ));

    body->statements.push_back(ifStmt(
        binary(BinaryOp::NotEqual, makeId("p"), intLiteral(0)),
        makeBranch(2)
    ));

    body->statements.push_back(ifStmt(
        binary(BinaryOp::Equal, intLiteral(0), makeId("p")),
        makeBranch(3)
    ));

    body->statements.push_back(ifStmt(makeId("p"), makeBranch(4)));

    // pointer == 1 is not a null pointer comparison
    body->statements.push_back(ifStmt(
        binary(BinaryOp::Equal, makeId("p"), intLiteral(1)),
        makeBranch(5)
    ));

    // different pointer base types cannot be compared
    body->statements.push_back(ifStmt(
        binary(BinaryOp::Equal, makeId("p"), makeId("c")),
        makeBranch(6)
    ));

    // pointer + float is invalid
    body->statements.push_back(assign(
        makeId("p"),
        binary(BinaryOp::Add, makeId("p"), realLiteral("1.5"))
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 3, "Pointer arithmetic and comparisons");
}


void testFunctionCallsAndPointerArguments() {
    Program program = makeProgram();

    // int read(const int *p) { return *p; }
    std::vector<VarDecl> readParameters;
    readParameters.push_back(makeVar(pointerTo(intType(), true), "p"));
    auto readBody = makeBlock();
    readBody->statements.push_back(returnStmt(
        unary(UnaryOp::Dereference, makeId("p"))
    ));
    program.functions.push_back(makeFunction(
        intType(), "read", std::move(readParameters), std::move(readBody)
    ));

    // int take(int *p) { return *p; }
    std::vector<VarDecl> takeParameters;
    takeParameters.push_back(makeVar(pointerTo(intType()), "p"));
    auto takeBody = makeBlock();
    takeBody->statements.push_back(returnStmt(
        unary(UnaryOp::Dereference, makeId("p"))
    ));
    program.functions.push_back(makeFunction(
        intType(), "take", std::move(takeParameters), std::move(takeBody)
    ));

    auto body = makeBlock();
    body->declarations.push_back(makeVar(intType(), "a"));
    body->declarations.push_back(makeVar(pointerTo(intType()), "p"));
    body->declarations.push_back(makeVar(pointerTo(intType(), true), "cp"));

    body->statements.push_back(assign(
        makeId("p"),
        unary(UnaryOp::AddressOf, makeId("a"))
    ));
    body->statements.push_back(assign(makeId("cp"), makeId("p")));

    body->statements.push_back(assign(makeId("a"), call1("read", makeId("p"))));
    body->statements.push_back(assign(makeId("a"), call1("read", makeId("cp"))));
    body->statements.push_back(assign(makeId("a"), call1("take", makeId("p"))));

    // const int* cannot be passed to int*
    body->statements.push_back(assign(makeId("a"), call1("take", makeId("cp"))));

    // null pointer constant is accepted for pointer parameters
    body->statements.push_back(assign(makeId("a"), call1("read", intLiteral(0))));
    body->statements.push_back(assign(makeId("a"), call1("take", intLiteral(0))));

    // wrong argument counts
    body->statements.push_back(assign(makeId("a"), call0("read")));
    body->statements.push_back(assign(
        makeId("a"),
        call2("take", makeId("p"), makeId("p"))
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 3, "Function calls and pointer arguments");
}


void testReturnTypeRules() {
    Program program = makeProgram();

    // int *id(int *p) { return p; }
    std::vector<VarDecl> idParameters;
    idParameters.push_back(makeVar(pointerTo(intType()), "p"));
    auto idBody = makeBlock();
    idBody->statements.push_back(returnStmt(makeId("p")));
    program.functions.push_back(makeFunction(
        pointerTo(intType()), "id", std::move(idParameters), std::move(idBody)
    ));

    // int *nil() { return 0; }
    auto nilBody = makeBlock();
    nilBody->statements.push_back(returnStmt(intLiteral(0)));
    program.functions.push_back(makeFunction(
        pointerTo(intType()), "nil", {}, std::move(nilBody)
    ));

    // int accepts char
    auto charReturnBody = makeBlock();
    charReturnBody->statements.push_back(returnStmt(charLiteral("'a'")));
    program.functions.push_back(makeFunction(
        intType(), "charResult", {}, std::move(charReturnBody)
    ));

    // int does not accept float
    auto floatReturnBody = makeBlock();
    floatReturnBody->statements.push_back(returnStmt(realLiteral("1.5")));
    program.functions.push_back(makeFunction(
        intType(), "floatResult", {}, std::move(floatReturnBody)
    ));

    // dropping const on a returned string literal is rejected
    auto badStringBody = makeBlock();
    badStringBody->statements.push_back(returnStmt(stringLiteral("x")));
    program.functions.push_back(makeFunction(
        pointerTo(charType()), "badString", {}, std::move(badStringBody)
    ));

    // const char* matches a string literal
    auto goodStringBody = makeBlock();
    goodStringBody->statements.push_back(returnStmt(stringLiteral("x")));
    program.functions.push_back(makeFunction(
        pointerTo(charType(), true), "goodString", {}, std::move(goodStringBody)
    ));

    expectErrorCount(program, 2, "Return type rules");
}


void testInitializerRules() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "a", 0, intLiteral(1)));
    body->declarations.push_back(makeVar(floatType(), "b", 0, intLiteral(2)));
    body->declarations.push_back(makeVar(pointerTo(intType()), "p", 0, intLiteral(0)));

    // char 数组可以由字符串字面量初始化
    body->declarations.push_back(makeVar(
        charType(), "text", 4, stringLiteral("abc")
    ));

    // 数组也可以用已退化为指针的数组标识符初始化指针
    body->declarations.push_back(makeVar(
        pointerTo(charType()),
        "t",
        0,
        makeId("text")
    ));

    // 非 char 数组不能从标量初始化
    body->declarations.push_back(makeVar(intType(), "arr", 2, intLiteral(0)));

    // pointer initializer from an earlier local
    body->declarations.push_back(makeVar(
        pointerTo(intType()),
        "q",
        0,
        unary(UnaryOp::AddressOf, makeId("a"))
    ));

    // string literals are const char*, so char* is invalid
    body->declarations.push_back(makeVar(
        pointerTo(charType()),
        "s",
        0,
        stringLiteral("x")
    ));

    body->declarations.push_back(makeVar(
        pointerTo(charType(), true),
        "cs",
        0,
        stringLiteral("x")
    ));

    // float initializer for int is invalid
    body->declarations.push_back(makeVar(
        intType(),
        "bad",
        0,
        realLiteral("1.5")
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 3, "Initializer rules");
}


void testScopesAndParameterVisibility() {
    Program program = makeProgram();

    // int f(int x) { { int x; x = 1; } return x; }
    // 参数与函数体最外层同层，但嵌套块可以遮蔽参数。
    std::vector<VarDecl> parameters;
    parameters.push_back(makeVar(intType(), "x"));

    auto fBody = makeBlock();

    auto nestedParameterBlock = makeBlock();
    nestedParameterBlock->declarations.push_back(makeVar(intType(), "x"));
    nestedParameterBlock->statements.push_back(assign(makeId("x"), intLiteral(1)));

    fBody->statements.push_back(std::move(nestedParameterBlock));
    fBody->statements.push_back(returnStmt(makeId("x")));

    program.functions.push_back(makeFunction(
        intType(), "f", std::move(parameters), std::move(fBody)
    ));

    // main with a nested block that shadows a.
    auto mainBody = makeBlock();
    mainBody->declarations.push_back(makeVar(intType(), "a"));

    auto nested = makeBlock();
    nested->declarations.push_back(makeVar(intType(), "a"));
    nested->statements.push_back(assign(makeId("a"), intLiteral(2)));

    mainBody->statements.push_back(assign(makeId("a"), intLiteral(1)));
    mainBody->statements.push_back(std::move(nested));
    mainBody->statements.push_back(assign(makeId("a"), intLiteral(3)));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(mainBody)
    ));

    expectNoErrors(program, "Scopes, shadowing and parameter visibility");
}


void testParameterAndTopLevelLocalConflict() {
    Program program = makeProgram();

    // 参数和函数体最外层声明共享作用域，重复声明应报错。
    std::vector<VarDecl> parameters;
    parameters.push_back(makeVar(intType(), "x"));

    auto body = makeBlock();
    body->declarations.push_back(makeVar(intType(), "x"));
    body->statements.push_back(returnStmt(makeId("x")));

    program.functions.push_back(makeFunction(
        intType(), "f", std::move(parameters), std::move(body)
    ));

    expectErrorCount(program, 1, "Parameter and top-level local conflict");
}


void testUndeclaredFunctionCall() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "a"));
    body->statements.push_back(assign(
        makeId("a"),
        call1("missing", intLiteral(1))
    ));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorContaining(program, "undeclared function", "Undeclared function call");
}


void testWriteRequiresNumericExpression() {
    Program program = makeProgram();
    auto body = makeBlock();

    body->declarations.push_back(makeVar(intType(), "a"));
    body->declarations.push_back(makeVar(pointerTo(intType()), "p"));

    body->statements.push_back(writeStmt(makeId("a")));
    body->statements.push_back(writeStmt(makeId("p")));

    program.functions.push_back(makeFunction(
        intType(), "main", {}, std::move(body)
    ));

    expectErrorCount(program, 1, "write requires numeric expression");
}

} // anonymous namespace


int main() {

    testValidProgram();

    // 原有语义错误用例
    testDuplicateDeclaration();
    testUndeclaredVariable();
    testAssignmentTypeMismatch();
    testInvalidModulo();

    // 函数签名与函数体
    testPrototypeThenDefinition();
    testConflictingPrototypes();
    testDuplicateDefinition();
    testUnnamedParameterInDefinition();
    testDuplicateParameters();
    testMainSignature();
    testMissingMainIsAllowed();
    testNonMainMustReturn();
    testReservedNames();

    // 指针、数组与表达式
    testPointerConstConversions();
    testAddressAndDereferenceRules();
    testSubscriptRules();
    testPointerArithmeticAndComparisons();
    testFunctionCallsAndPointerArguments();
    testReturnTypeRules();
    testInitializerRules();
    testScopesAndParameterVisibility();
    testParameterAndTopLevelLocalConflict();
    testUndeclaredFunctionCall();
    testWriteRequiresNumericExpression();

    std::cout << "\nAll Semantic tests passed!\n";

    return 0;
}
