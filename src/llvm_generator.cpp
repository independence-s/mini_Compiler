#include "llvm_generator.hpp"
#include "ast.hpp"
#include "llvm_context.hpp"

#include <llvm/ADT/APFloat.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/raw_ostream.h>

#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace minic {
namespace {

[[noreturn]] void codegenError(SourceLocation location, const char* message) {
    throw std::runtime_error("Code generation error at line " + std::to_string(location.line) +
                             ", column " + std::to_string(location.column) + ": " + message);
}

bool parseUnsigned(std::string_view spelling, int base, std::uint32_t limit, std::uint32_t& value) {
    if (spelling.empty()) {
        return false;
    }
    const auto* end = spelling.data() + spelling.size();
    const auto parsed = std::from_chars(spelling.data(), end, value, base);
    return parsed.ec == std::errc{} && parsed.ptr == end && value <= limit;
}

constexpr std::uint32_t maxInt = std::numeric_limits<std::int32_t>::max();

std::uint32_t integerLiteral(const LiteralExpr& literal, std::uint32_t limit) {
    std::uint32_t value = 0;
    if (!parseUnsigned(literal.value, 10, limit, value)) {
        codegenError(literal.location, "integer literal is out of range for i32");
    }
    return value;
}

std::uint32_t characterLiteral(const LiteralExpr& literal) {
    const std::string_view text(literal.value);
    if (text.size() >= 3 && text.front() == '\'' && text.back() == '\'') {
        const auto payload = text.substr(1, text.size() - 2);
        if (payload.size() == 1 && payload.front() != '\\' && payload.front() != '\'') {
            return static_cast<unsigned char>(payload.front());
        }
        if (payload.size() >= 2 && payload.front() == '\\') {
            const auto escape = payload.substr(1);
            if (escape.size() == 1) {
                switch (escape.front()) {
                    case 'a': return '\a';
                    case 'b': return '\b';
                    case 'f': return '\f';
                    case 'n': return '\n';
                    case 'r': return '\r';
                    case 't': return '\t';
                    case 'v': return '\v';
                    case '\\': return '\\';
                    case '\'': return '\'';
                    case '"': return '"';
                    case '?': return '?';
                }
            }
            std::uint32_t value = 0;
            if (escape.front() == 'x' ? parseUnsigned(escape.substr(1), 16, 255, value)
                                      : escape.size() <= 3 && parseUnsigned(escape, 8, 255, value)) {
                return value;
            }
        }
    }
    codegenError(literal.location, "invalid single-byte character literal");
}

class Emitter {
public:
    std::string generate(const Program& program) {
        if (!program.body) {
            codegenError(program.location, "program body is missing");
        }
        auto* mainType = llvm::FunctionType::get(ir_.getInt32Ty(), false);
        auto* mainFunction = llvm::Function::Create(
            mainType, llvm::Function::ExternalLinkage, "main", context_.module());
        ir_.SetInsertPoint(llvm::BasicBlock::Create(ir_.getContext(), "entry", mainFunction));
        emitBlock(*program.body);
        // MiniC's current grammar has no explicit return statement.
        ir_.CreateRet(ir_.getInt32(0));

        std::string diagnostic;
        llvm::raw_string_ostream errors(diagnostic);
        if (llvm::verifyModule(context_.module(), &errors)) {
            throw std::runtime_error("LLVM IR verification failed:\n" + errors.str());
        }
        std::string output;
        llvm::raw_string_ostream stream(output);
        context_.module().print(stream, nullptr);
        return output;
    }

private:
    CodegenContext context_;
    llvm::IRBuilder<>& ir_ = context_.builder();
    llvm::Constant* intFormat_ = nullptr;
    llvm::Constant* floatFormat_ = nullptr;

    llvm::BasicBlock* block(const char* name) {
        return llvm::BasicBlock::Create(ir_.getContext(), name, ir_.GetInsertBlock()->getParent());
    }

    llvm::Value* load(llvm::AllocaInst* address, const std::string& name) {
        return ir_.CreateLoad(address->getAllocatedType(), address, name + ".value");
    }

    llvm::Value* asInt(llvm::Value* value) {
        auto* type = value->getType();
        if (type->isIntegerTy(32)) {
            return value;
        }
        if (type->isIntegerTy(8) || type->isIntegerTy(1)) {
            // char is an unsigned byte; bool is represented by i1.
            return ir_.CreateZExt(value, ir_.getInt32Ty(), "promote.int");
        }
        throw std::logic_error("expected an integer value in analyzed AST");
    }

    llvm::Value* asFloat(llvm::Value* value) {
        if (value->getType()->isFloatTy()) {
            return value;
        }
        return ir_.CreateSIToFP(asInt(value), ir_.getFloatTy(), "promote.float");
    }

    llvm::Value* asCondition(llvm::Value* value) {
        auto* type = value->getType();
        if (type->isIntegerTy(1)) {
            return value;
        }
        auto* zero = llvm::Constant::getNullValue(type);
        // Unordered-or-not-equal makes NaN truthy, as in a C scalar condition.
        return type->isFloatTy() ? ir_.CreateFCmpUNE(value, zero, "truthy")
                                 : ir_.CreateICmpNE(value, zero, "truthy");
    }

    void emitWrite(const WriteStmt& stmt) {
        auto* value = emitExpression(*stmt.expression);
        const bool floating = value->getType()->isFloatTy();
        auto*& format = floating ? floatFormat_ : intFormat_;
        if (!format) {
            format = ir_.CreateGlobalStringPtr(floating ? "%.9g" : "%d",
                                               floating ? ".fmt.float" : ".fmt.int");
        }
        // C varargs promote float to double. Narrow integers are passed as i32.
        auto* argument = floating ? ir_.CreateFPExt(value, ir_.getDoubleTy(), "write.double")
                                  : asInt(value);
        auto* signature = llvm::FunctionType::get(ir_.getInt32Ty(), {ir_.getInt8PtrTy()}, true);
        auto printfFunction = context_.module().getOrInsertFunction("printf", signature);
        ir_.CreateCall(printfFunction, {format, argument});
    }

    void emitBlock(const BlockStmt& stmt) {
        context_.enterScope();
        for (const auto& declaration : stmt.declarations) {
            context_.declareLocal(declaration);
        }
        for (const auto& child : stmt.statements) {
            emitStatement(*child);
        }
        context_.exitScope();
    }

    void emitIf(const IfStmt& stmt) {
        auto* condition = asCondition(emitExpression(*stmt.condition));
        auto* thenBlock = block("if.then");
        auto* elseBlock = stmt.elseBranch ? block("if.else") : nullptr;
        auto* end = block("if.end");
        ir_.CreateCondBr(condition, thenBlock, elseBlock ? elseBlock : end);

        ir_.SetInsertPoint(thenBlock);
        emitBlock(*stmt.thenBranch);
        ir_.CreateBr(end);
        if (elseBlock) {
            ir_.SetInsertPoint(elseBlock);
            emitBlock(*stmt.elseBranch);
            ir_.CreateBr(end);
        }
        ir_.SetInsertPoint(end);
    }

    void emitWhile(const WhileStmt& stmt) {
        auto* test = block("while.test");
        auto* body = block("while.body");
        auto* end = block("while.end");
        ir_.CreateBr(test);

        ir_.SetInsertPoint(test);
        auto* condition = asCondition(emitExpression(*stmt.condition));
        ir_.CreateCondBr(condition, body, end);
        ir_.SetInsertPoint(body);
        emitBlock(*stmt.body);
        ir_.CreateBr(test);
        ir_.SetInsertPoint(end);
    }

    void emitStatement(const Stmt& stmt) {
        if (const auto* nested = dynamic_cast<const BlockStmt*>(&stmt)) {
            emitBlock(*nested);
        } else if (const auto* assign = dynamic_cast<const AssignStmt*>(&stmt)) {
            auto* address = context_.lookupLocal(assign->name);
            auto* value = emitExpression(*assign->value);
            auto* target = address->getAllocatedType();
            if (target->isFloatTy()) {
                value = asFloat(value);
            } else if (target->isIntegerTy(32)) {
                value = asInt(value);
            }
            ir_.CreateStore(value, address);
        } else if (const auto* write = dynamic_cast<const WriteStmt*>(&stmt)) {
            emitWrite(*write);
        } else if (const auto* conditional = dynamic_cast<const IfStmt*>(&stmt)) {
            emitIf(*conditional);
        } else if (const auto* loop = dynamic_cast<const WhileStmt*>(&stmt)) {
            emitWhile(*loop);
        } else {
            codegenError(stmt.location, "unsupported statement");
        }
    }

    llvm::Value* emitLiteral(const LiteralExpr& literal) {
        switch (literal.kind) {
            case LiteralKind::Integer:
                return ir_.getInt32(integerLiteral(literal, maxInt));
            case LiteralKind::Character:
                return ir_.getInt8(characterLiteral(literal));
            case LiteralKind::Real: {
                llvm::APFloat value(llvm::APFloat::IEEEsingle());
                const auto rounding = llvm::APFloat::rmNearestTiesToEven;
                auto status = value.convertFromString(literal.value, rounding);
                if (!status) {
                    llvm::consumeError(status.takeError());
                    codegenError(literal.location, "invalid float literal");
                }
                if (*status & (llvm::APFloat::opInvalidOp | llvm::APFloat::opOverflow)) {
                    codegenError(literal.location, "float literal is out of range");
                }
                return llvm::ConstantFP::get(ir_.getContext(), value);
            }
        }
        codegenError(literal.location, "unsupported literal");
    }

    llvm::Value* emitUnary(const UnaryExpr& unary) {
        if (unary.op == UnaryOp::LogicalNot) {
            return ir_.CreateNot(asCondition(emitExpression(*unary.operand)), "not");
        }
        // The lexer leaves the sign as a separate AST node; permit INT32_MIN.
        const auto* literal = dynamic_cast<const LiteralExpr*>(unary.operand.get());
        if (literal && literal->kind == LiteralKind::Integer) {
            return ir_.getInt32(0u - integerLiteral(*literal, maxInt + 1));
        }
        auto* operand = emitExpression(*unary.operand);
        return operand->getType()->isFloatTy() ? ir_.CreateFNeg(operand, "neg")
                                              : ir_.CreateNeg(asInt(operand), "neg");
    }

    llvm::Value* emitShortCircuit(const BinaryExpr& binary) {
        const bool isAnd = binary.op == BinaryOp::LogicalAnd;
        auto* lhs = asCondition(emitExpression(*binary.left));
        auto* lhsExit = ir_.GetInsertBlock();
        auto* rhsBlock = block("logic.rhs");
        auto* end = block("logic.end");
        ir_.CreateCondBr(lhs, isAnd ? rhsBlock : end, isAnd ? end : rhsBlock);

        ir_.SetInsertPoint(rhsBlock);
        auto* rhs = asCondition(emitExpression(*binary.right));
        auto* rhsExit = ir_.GetInsertBlock(); // nested logic may end in a different block
        ir_.CreateBr(end);

        ir_.SetInsertPoint(end);
        auto* result = ir_.CreatePHI(ir_.getInt1Ty(), 2, "logic");
        result->addIncoming(ir_.getInt1(!isAnd), lhsExit);
        result->addIncoming(rhs, rhsExit);
        return result;
    }

    llvm::Value* emitBinary(const BinaryExpr& binary) {
        if (binary.op == BinaryOp::LogicalAnd || binary.op == BinaryOp::LogicalOr) {
            return emitShortCircuit(binary);
        }
        auto* lhs = emitExpression(*binary.left);
        auto* rhs = emitExpression(*binary.right);
        const bool floating = lhs->getType()->isFloatTy() || rhs->getType()->isFloatTy();
        if (floating) {
            lhs = asFloat(lhs);
            rhs = asFloat(rhs);
        } else if (!(lhs->getType()->isIntegerTy(1) && rhs->getType()->isIntegerTy(1))) {
            // Two i1 values can only be compared for equality by the frontend.
            lhs = asInt(lhs);
            rhs = asInt(rhs);
        }

        switch (binary.op) {
            case BinaryOp::Add: return floating ? ir_.CreateFAdd(lhs, rhs, "sum") : ir_.CreateAdd(lhs, rhs, "sum");
            case BinaryOp::Sub: return floating ? ir_.CreateFSub(lhs, rhs, "diff") : ir_.CreateSub(lhs, rhs, "diff");
            case BinaryOp::Mul: return floating ? ir_.CreateFMul(lhs, rhs, "product") : ir_.CreateMul(lhs, rhs, "product");
            case BinaryOp::Div: return floating ? ir_.CreateFDiv(lhs, rhs, "quotient") : ir_.CreateSDiv(lhs, rhs, "quotient");
            case BinaryOp::Mod: return ir_.CreateSRem(lhs, rhs, "remainder");
            case BinaryOp::Less: return floating ? ir_.CreateFCmpOLT(lhs, rhs, "lt") : ir_.CreateICmpSLT(lhs, rhs, "lt");
            case BinaryOp::LessEqual: return floating ? ir_.CreateFCmpOLE(lhs, rhs, "le") : ir_.CreateICmpSLE(lhs, rhs, "le");
            case BinaryOp::Greater: return floating ? ir_.CreateFCmpOGT(lhs, rhs, "gt") : ir_.CreateICmpSGT(lhs, rhs, "gt");
            case BinaryOp::GreaterEqual: return floating ? ir_.CreateFCmpOGE(lhs, rhs, "ge") : ir_.CreateICmpSGE(lhs, rhs, "ge");
            case BinaryOp::Equal: return floating ? ir_.CreateFCmpOEQ(lhs, rhs, "eq") : ir_.CreateICmpEQ(lhs, rhs, "eq");
            case BinaryOp::NotEqual: return floating ? ir_.CreateFCmpUNE(lhs, rhs, "ne") : ir_.CreateICmpNE(lhs, rhs, "ne");
            case BinaryOp::LogicalAnd:
            case BinaryOp::LogicalOr: break;
        }
        codegenError(binary.location, "unsupported binary operator");
    }

    llvm::Value* emitExpression(const Expr& expr) {
        if (const auto* literal = dynamic_cast<const LiteralExpr*>(&expr)) {
            return emitLiteral(*literal);
        }
        if (const auto* id = dynamic_cast<const IdentifierExpr*>(&expr)) {
            return load(context_.lookupLocal(id->name), id->name);
        }
        if (const auto* unary = dynamic_cast<const UnaryExpr*>(&expr)) {
            return emitUnary(*unary);
        }
        if (const auto* binary = dynamic_cast<const BinaryExpr*>(&expr)) {
            return emitBinary(*binary);
        }
        codegenError(expr.location, "unsupported expression");
    }
};

} // namespace

std::string LLVMGenerator::generate(const Program& program) const {
    return Emitter{}.generate(program);
}

} // namespace minic
