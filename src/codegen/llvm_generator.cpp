#include "llvm_generator.hpp"
#include "ast.hpp"
#include "llvm_context.hpp"

#include <llvm/ADT/APFloat.h>
#include <llvm/IR/Attributes.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/raw_ostream.h>

#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace minic {
namespace {

[[noreturn]] void codegenError(SourceLocation location, const std::string& message) {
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

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Decode one character escape after the backslash at text[position - 1].
// `position` is advanced past the complete escape sequence. Oversized
// numeric escapes are rejected when truncate is false (character constants)
// and byte-truncated otherwise (a common permissive treatment of strings).
bool decodeEscape(std::string_view text, std::size_t& position, unsigned char& value,
                  bool truncate = true) {
    if (position >= text.size()) {
        return false;
    }
    const char escape = text[position++];
    switch (escape) {
        case 'a': value = '\a'; return true;
        case 'b': value = '\b'; return true;
        case 'f': value = '\f'; return true;
        case 'n': value = '\n'; return true;
        case 'r': value = '\r'; return true;
        case 't': value = '\t'; return true;
        case 'v': value = '\v'; return true;
        case '\\': value = '\\'; return true;
        case '\'': value = '\''; return true;
        case '"': value = '"'; return true;
        case '?': value = '?'; return true;
        case 'x': {
            const std::size_t start = position;
            std::uint32_t code = 0;
            while (position < text.size()) {
                const int digit = hexDigit(text[position]);
                if (digit < 0) {
                    break;
                }
                code = code * 16 + static_cast<std::uint32_t>(digit);
                ++position;
            }
            if (position == start) {
                return false;
            }
            if (!truncate && code > 0xffu) {
                return false;
            }
            // C character/string escapes are byte-sized. Permissive truncation
            // matches the usual compiler behavior for oversized \x escapes.
            value = static_cast<unsigned char>(code & 0xffu);
            return true;
        }
        default:
            break;
    }
    if (escape >= '0' && escape <= '7') {
        std::uint32_t code = static_cast<std::uint32_t>(escape - '0');
        int digits = 1;
        while (digits < 3 && position < text.size() &&
               text[position] >= '0' && text[position] <= '7') {
            code = code * 8 + static_cast<std::uint32_t>(text[position] - '0');
            ++position;
            ++digits;
        }
        if (!truncate && code > 0xffu) {
            return false;
        }
        value = static_cast<unsigned char>(code & 0xffu);
        return true;
    }
    return false;
}

std::string decodeStringLiteral(const LiteralExpr& literal) {
    std::string_view text = literal.value;
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
        text = text.substr(1, text.size() - 2);
    } else if (!text.empty() && text.front() == '"') {
        text = text.substr(1);
    }

    std::string bytes;
    bytes.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i++];
        if (c != '\\') {
            bytes.push_back(c);
            continue;
        }
        if (i >= text.size()) {
            codegenError(literal.location, "unterminated escape sequence in string literal");
        }
        // A backslash-newline is a line continuation and contributes no byte.
        if (text[i] == '\n' || text[i] == '\r') {
            if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
                ++i;
            }
            ++i;
            continue;
        }
        unsigned char value = 0;
        if (!decodeEscape(text, i, value)) {
            codegenError(literal.location, "invalid escape sequence in string literal");
        }
        bytes.push_back(static_cast<char>(value));
    }
    return bytes;
}

std::uint32_t characterLiteral(const LiteralExpr& literal) {
    std::string_view text = literal.value;
    if (text.size() >= 2 && text.front() == '\'' && text.back() == '\'') {
        text = text.substr(1, text.size() - 2);
    } else if (!text.empty() && text.front() == '\'') {
        text = text.substr(1);
    }

    if (text.size() == 1 && text.front() != '\\' && text.front() != '\'') {
        return static_cast<unsigned char>(text.front());
    }
    if (text.size() >= 2 && text.front() == '\\') {
        std::size_t position = 1;
        unsigned char value = 0;
        if (decodeEscape(text, position, value, false) && position == text.size()) {
            return value;
        }
    }
    codegenError(literal.location, "invalid single-byte character literal");
}

class Emitter {
public:
    std::string generate(const Program& program) {
        if (program.functions.empty()) {
            codegenError(program.location, "program has no functions");
        }

        // Register every prototype and definition before emitting bodies so
        // calls can resolve forward declarations and cross-file externs.
        declareFunctions(program);

        for (const auto& function : program.functions) {
            if (function.body) {
                emitFunction(function);
            }
        }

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
    std::unordered_map<std::string, llvm::Function*> functions_;
    std::unordered_map<std::string, bool> definedFunctions_;
    llvm::Function* currentFunction_ = nullptr;
    llvm::Constant* intFormat_ = nullptr;
    llvm::Constant* floatFormat_ = nullptr;

    llvm::Type* typeFor(const Type& type) { return context_.typeFor(type); }

    llvm::BasicBlock* block(const char* name) {
        return llvm::BasicBlock::Create(ir_.getContext(), name, ir_.GetInsertBlock()->getParent());
    }

    bool blockTerminated() const { return ir_.GetInsertBlock()->getTerminator() != nullptr; }

    llvm::Value* load(llvm::Value* address, llvm::Type* type, const std::string& name) {
        return ir_.CreateLoad(type, address, name);
    }

    llvm::Value* decayArray(llvm::Value* address, llvm::Type* arrayType,
                            const std::string& name) {
        if (!arrayType->isArrayTy()) {
            throw std::logic_error("array decay of a non-array object");
        }
        auto* zero = ir_.getInt32(0);
        return ir_.CreateInBoundsGEP(arrayType, address, {zero, zero}, name);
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
        if (type->isPointerTy()) {
            auto* nullPointer = llvm::ConstantPointerNull::get(
                llvm::cast<llvm::PointerType>(type));
            return ir_.CreateICmpNE(value, nullPointer, "truthy");
        }
        if (type->isFloatTy()) {
            // Unordered-or-not-equal makes NaN truthy, as in a C scalar condition.
            return ir_.CreateFCmpUNE(value, llvm::ConstantFP::get(type, 0.0), "truthy");
        }
        if (type->isIntegerTy()) {
            return ir_.CreateICmpNE(value, llvm::ConstantInt::get(type, 0), "truthy");
        }
        throw std::logic_error("expected a scalar condition in analyzed AST");
    }

    bool isZeroInteger(llvm::Value* value) const {
        const auto* constant = llvm::dyn_cast<llvm::ConstantInt>(value);
        return constant != nullptr && constant->isZero();
    }

    // Convert a value to the scalar or pointer type expected by its context.
    // Semantic analysis has already checked compatibility; these conversions
    // only materialize the representation (for example char to i32).
    llvm::Value* coerce(llvm::Value* value, llvm::Type* target, SourceLocation location) {
        auto* source = value->getType();
        if (source == target) {
            return value;
        }

        if (target->isPointerTy() && isZeroInteger(value)) {
            return llvm::ConstantPointerNull::get(llvm::cast<llvm::PointerType>(target));
        }
        if (target->isFloatTy() && (source->isIntegerTy(8) || source->isIntegerTy(32))) {
            return asFloat(value);
        }
        if (target->isIntegerTy(32) && source->isIntegerTy(8)) {
            return asInt(value);
        }
        codegenError(location, "unsupported value conversion in analyzed AST");
    }

    llvm::Value* widenIndex(llvm::Value* index) {
        auto* type = index->getType();
        if (type->isIntegerTy(8)) {
            return ir_.CreateZExt(index, ir_.getInt64Ty(), "index");
        }
        if (type->isIntegerTy(32)) {
            return ir_.CreateSExt(index, ir_.getInt64Ty(), "index");
        }
        throw std::logic_error("expected an int or char pointer offset");
    }

    llvm::Value* pointerOffset(llvm::Value* pointer, llvm::Value* index, bool negate,
                               SourceLocation location) {
        if (!pointer->getType()->isPointerTy()) {
            codegenError(location, "pointer offset requires a pointer operand");
        }
        if (!index->getType()->isIntegerTy()) {
            codegenError(location, "pointer offset requires an integer operand");
        }
        auto* offset = widenIndex(index);
        if (negate) {
            offset = ir_.CreateNeg(offset, "index.neg");
        }
        auto* element = pointer->getType()->getPointerElementType();
        return ir_.CreateGEP(element, pointer, offset, negate ? "pointer.sub" : "pointer.add");
    }

    void addABIAttributes(llvm::Function* function) {
        // MiniC lowers for the RV64 Linux ABI eventually, but the IR stays
        // target-independent (no triple) so host lli can still run it.
        auto addForType = [&](llvm::Type* type, unsigned index) {
            if (type->isIntegerTy(32)) {
                function->addAttributeAtIndex(index,
                    llvm::Attribute::get(function->getContext(), llvm::Attribute::SExt));
            } else if (type->isIntegerTy(8) || type->isIntegerTy(1)) {
                function->addAttributeAtIndex(index,
                    llvm::Attribute::get(function->getContext(), llvm::Attribute::ZExt));
            }
        };

        addForType(function->getReturnType(), llvm::AttributeList::ReturnIndex);
        for (unsigned i = 0; i < function->arg_size(); ++i) {
            addForType(function->getFunctionType()->getParamType(i),
                       i + llvm::AttributeList::FirstArgIndex);
        }
    }

    llvm::Type* parameterType(const VarDecl& parameter) {
        // Parameters have normally already decayed; tolerate an array declarator
        // in a malformed/hand-built AST.
        if (parameter.arraySize != 0 && !parameter.dataType.isPointer) {
            return llvm::PointerType::get(
                typeFor(Type(parameter.dataType.base, false, parameter.dataType.isConst)), 0);
        }
        return typeFor(parameter.dataType);
    }

    llvm::FunctionType* functionType(const FunctionDecl& function) {
        std::vector<llvm::Type*> parameters;
        parameters.reserve(function.parameters.size());
        for (const auto& parameter : function.parameters) {
            parameters.push_back(parameterType(parameter));
        }
        return llvm::FunctionType::get(typeFor(function.resultType), parameters, false);
    }

    void declareFunctions(const Program& program) {
        for (const auto& declaration : program.functions) {
            auto* signature = functionType(declaration);
            const auto found = functions_.find(declaration.name);
            if (found != functions_.end()) {
                if (found->second->getFunctionType() != signature) {
                    codegenError(declaration.location,
                                 "conflicting declarations of function '" +
                                 declaration.name + "'");
                }
                continue;
            }

            auto* function = llvm::Function::Create(
                signature, llvm::Function::ExternalLinkage, declaration.name,
                context_.module());
            addABIAttributes(function);
            functions_.emplace(declaration.name, function);
        }
    }

    void emitFunction(const FunctionDecl& declaration) {
        const auto found = functions_.find(declaration.name);
        if (found == functions_.end()) {
            codegenError(declaration.location,
                         "function '" + declaration.name + "' was not declared");
        }
        llvm::Function* function = found->second;
        if (definedFunctions_.count(declaration.name) != 0) {
            codegenError(declaration.location,
                         "function '" + declaration.name + "' is defined more than once");
        }
        definedFunctions_[declaration.name] = true;

        currentFunction_ = function;
        auto* entry = llvm::BasicBlock::Create(ir_.getContext(), "entry", function);
        ir_.SetInsertPoint(entry);

        context_.enterScope();
        auto argument = function->arg_begin();
        for (const auto& parameter : declaration.parameters) {
            if (argument == function->arg_end()) {
                break;
            }

            // A parameter is a local pointer/scalar object; array parameters
            // have already decayed to a pointer type in the AST.
            VarDecl local;
            local.dataType = parameter.dataType;
            local.name = parameter.name;
            local.location = parameter.location;
            local.arraySize = parameter.arraySize;
            if (local.arraySize != 0) {
                local.dataType = Type(local.dataType.base, true, local.dataType.isConst);
                local.arraySize = 0;
            }
            if (!local.name.empty()) {
                context_.declareLocal(local);
                const auto slot = context_.lookupLocal(local.name);
                ir_.CreateStore(&*argument, slot.address);
            }
            ++argument;
        }

        emitBlock(*declaration.body, false);

        if (!blockTerminated()) {
            if (declaration.name == "main") {
                // main falls through to an implicit successful exit status.
                ir_.CreateRet(llvm::Constant::getNullValue(function->getReturnType()));
            } else {
                // Semantic analysis should reject a non-void function with a
                // reachable end, but keep the IR well formed if it does not.
                ir_.CreateUnreachable();
            }
        }

        context_.exitScope();
        currentFunction_ = nullptr;
    }

    void emitBlock(const BlockStmt& stmt, bool createScope = true) {
        if (createScope) {
            context_.enterScope();
        }
        for (const auto& declaration : stmt.declarations) {
            context_.declareLocal(declaration);
            emitInitializer(declaration);
        }
        for (const auto& child : stmt.statements) {
            if (blockTerminated()) {
                break;
            }
            emitStatement(*child);
        }
        if (createScope) {
            context_.exitScope();
        }
    }

    void emitInitializer(const VarDecl& declaration) {
        if (!declaration.initializer) {
            return;
        }
        const auto local = context_.lookupLocal(declaration.name);

        if (local.isArray()) {
            // The only array initializer represented by the current AST is a
            // character array initialized from a string literal.
            const auto* literal =
                dynamic_cast<const LiteralExpr*>(declaration.initializer.get());
            if (!literal || literal->kind != LiteralKind::String ||
                local.type.base != DataType::Char || local.type.isPointer) {
                codegenError(declaration.location,
                             "unsupported array initializer for '" +
                             declaration.name + "'");
            }
            const auto bytes = decodeStringLiteral(*literal);
            if (bytes.size() > local.arraySize) {
                codegenError(declaration.location,
                             "initializer string for char array '" +
                             declaration.name + "' is too long");
            }
            auto* arrayType = local.address->getAllocatedType();
            for (std::size_t i = 0; i < local.arraySize; ++i) {
                const auto byte = i < bytes.size()
                    ? static_cast<unsigned char>(bytes[i])
                    : static_cast<unsigned char>(0);
                auto* address = ir_.CreateInBoundsGEP(
                    arrayType, local.address,
                    {ir_.getInt32(0), ir_.getInt32(static_cast<std::uint32_t>(i))},
                    declaration.name + ".init");
                ir_.CreateStore(ir_.getInt8(byte), address);
            }
            return;
        }

        auto* value = emitExpression(*declaration.initializer);
        value = coerce(value, local.address->getAllocatedType(), declaration.location);
        ir_.CreateStore(value, local.address);
    }

    void emitWrite(const WriteStmt& stmt) {
        auto* value = emitExpression(*stmt.expression);
        if (value->getType()->isPointerTy()) {
            codegenError(stmt.expression->location,
                         "write requires a numeric expression");
        }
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
        llvm::Function* printfFunction = context_.module().getFunction("printf");
        if (!printfFunction) {
            printfFunction = llvm::Function::Create(
                signature, llvm::Function::ExternalLinkage, "printf", context_.module());
        } else if (!printfFunction->isVarArg() ||
                   printfFunction->getFunctionType()->getNumParams() != 1 ||
                   printfFunction->getFunctionType()->getParamType(0) != ir_.getInt8PtrTy()) {
            codegenError(stmt.location, "printf has an incompatible declaration");
        }
        ir_.CreateCall(printfFunction, {format, argument});
    }

    void emitIf(const IfStmt& stmt) {
        auto* condition = asCondition(emitExpression(*stmt.condition));
        auto* thenBlock = block("if.then");
        auto* elseBlock = stmt.elseBranch ? block("if.else") : nullptr;
        auto* end = block("if.end");
        ir_.CreateCondBr(condition, thenBlock, elseBlock ? elseBlock : end);

        ir_.SetInsertPoint(thenBlock);
        emitBlock(*stmt.thenBranch);
        if (!blockTerminated()) {
            ir_.CreateBr(end);
        }
        if (elseBlock) {
            ir_.SetInsertPoint(elseBlock);
            emitBlock(*stmt.elseBranch);
            if (!blockTerminated()) {
                ir_.CreateBr(end);
            }
        }
        // If both branches returned, there is no continuation.
        if (end->use_empty()) {
            end->eraseFromParent();
        } else {
            ir_.SetInsertPoint(end);
        }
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
        if (!blockTerminated()) {
            ir_.CreateBr(test);
        }
        ir_.SetInsertPoint(end);
    }

    void emitStatement(const Stmt& stmt) {
        if (const auto* nested = dynamic_cast<const BlockStmt*>(&stmt)) {
            emitBlock(*nested);
        } else if (const auto* assign = dynamic_cast<const AssignStmt*>(&stmt)) {
            const auto target = emitAddress(*assign->target);
            if (target.objectType->isArrayTy()) {
                codegenError(assign->target->location, "cannot assign to an array");
            }
            auto* value = emitExpression(*assign->value);
            value = coerce(value, target.objectType, assign->location);
            ir_.CreateStore(value, target.address);
        } else if (const auto* write = dynamic_cast<const WriteStmt*>(&stmt)) {
            emitWrite(*write);
        } else if (const auto* result = dynamic_cast<const ReturnStmt*>(&stmt)) {
            auto* value = emitExpression(*result->expression);
            value = coerce(value, currentFunction_->getReturnType(), result->location);
            ir_.CreateRet(value);
        } else if (const auto* conditional = dynamic_cast<const IfStmt*>(&stmt)) {
            emitIf(*conditional);
        } else if (const auto* loop = dynamic_cast<const WhileStmt*>(&stmt)) {
            emitWhile(*loop);
        } else if (const auto* expression = dynamic_cast<const ExprStmt*>(&stmt)) {
            emitExpression(*expression->expression);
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
            case LiteralKind::String: {
                // CreateGlobalStringPtr appends the terminating NUL and emits a
                // private global constant for the bytes.
                return ir_.CreateGlobalStringPtr(decodeStringLiteral(literal), ".str");
            }
        }
        codegenError(literal.location, "unsupported literal");
    }

    struct Address {
        llvm::Value* address = nullptr;
        llvm::Type* objectType = nullptr;
    };

    Address emitAddress(const Expr& expr) {
        if (const auto* id = dynamic_cast<const IdentifierExpr*>(&expr)) {
            const auto local = context_.lookupLocal(id->name);
            return Address{local.address, local.address->getAllocatedType()};
        }
        if (const auto* unary = dynamic_cast<const UnaryExpr*>(&expr)) {
            if (unary->op == UnaryOp::Dereference) {
                auto* value = emitExpression(*unary->operand);
                if (!value->getType()->isPointerTy()) {
                    codegenError(unary->location,
                                 "dereference requires a pointer operand");
                }
                return Address{value, value->getType()->getPointerElementType()};
            }
        }
        if (const auto* subscript = dynamic_cast<const SubscriptExpr*>(&expr)) {
            auto* base = emitExpression(*subscript->base);
            if (!base->getType()->isPointerTy()) {
                codegenError(subscript->location,
                             "subscript requires an array or pointer base");
            }
            auto* index = widenIndex(emitExpression(*subscript->index));
            auto* element = base->getType()->getPointerElementType();
            return Address{ir_.CreateGEP(element, base, index, "index.address"), element};
        }
        codegenError(expr.location, "expression is not an assignable lvalue");
    }

    llvm::Value* emitUnary(const UnaryExpr& unary) {
        if (unary.op == UnaryOp::LogicalNot) {
            return ir_.CreateNot(asCondition(emitExpression(*unary.operand)), "not");
        }
        if (unary.op == UnaryOp::AddressOf) {
            const auto address = emitAddress(*unary.operand);
            return address.address;
        }
        if (unary.op == UnaryOp::Dereference) {
            const auto address = emitAddress(unary);
            if (address.objectType->isArrayTy()) {
                return decayArray(address.address, address.objectType, "deref.decay");
            }
            return load(address.address, address.objectType, "deref.value");
        }

        // The lexer leaves the sign as a separate AST node; permit INT32_MIN.
        const auto* literal = dynamic_cast<const LiteralExpr*>(unary.operand.get());
        if (literal && literal->kind == LiteralKind::Integer) {
            return ir_.getInt32(0u - integerLiteral(*literal, maxInt + 1));
        }
        auto* operand = emitExpression(*unary.operand);
        if (operand->getType()->isPointerTy()) {
            codegenError(unary.location, "unary '-' requires a numeric operand");
        }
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

    llvm::Value* emitComparison(BinaryOp op, llvm::Value* lhs, llvm::Value* rhs,
                                SourceLocation location) {
        const bool lhsPointer = lhs->getType()->isPointerTy();
        const bool rhsPointer = rhs->getType()->isPointerTy();

        if (op == BinaryOp::Equal || op == BinaryOp::NotEqual) {
            if (lhsPointer || rhsPointer) {
                if (lhsPointer && rhsPointer) {
                    if (lhs->getType() != rhs->getType()) {
                        rhs = ir_.CreateBitCast(rhs, lhs->getType(), "compare.cast");
                    }
                } else {
                    auto* pointer = lhsPointer ? lhs : rhs;
                    auto* integer = lhsPointer ? rhs : lhs;
                    if (!isZeroInteger(integer)) {
                        codegenError(location,
                                     "cannot compare a pointer with a non-null integer");
                    }
                    rhs = llvm::ConstantPointerNull::get(
                        llvm::cast<llvm::PointerType>(pointer->getType()));
                    lhs = pointer;
                }
                return op == BinaryOp::Equal ? ir_.CreateICmpEQ(lhs, rhs, "eq")
                                             : ir_.CreateICmpNE(lhs, rhs, "ne");
            }
        } else if (lhsPointer || rhsPointer) {
            if (!(lhsPointer && rhsPointer)) {
                codegenError(location, "cannot compare a pointer with an integer");
            }
            if (lhs->getType() != rhs->getType()) {
                rhs = ir_.CreateBitCast(rhs, lhs->getType(), "compare.cast");
            }
            auto* leftAddress = ir_.CreatePtrToInt(lhs, ir_.getInt64Ty(), "address.left");
            auto* rightAddress = ir_.CreatePtrToInt(rhs, ir_.getInt64Ty(), "address.right");
            switch (op) {
                case BinaryOp::Less:
                    return ir_.CreateICmpULT(leftAddress, rightAddress, "lt");
                case BinaryOp::LessEqual:
                    return ir_.CreateICmpULE(leftAddress, rightAddress, "le");
                case BinaryOp::Greater:
                    return ir_.CreateICmpUGT(leftAddress, rightAddress, "gt");
                case BinaryOp::GreaterEqual:
                    return ir_.CreateICmpUGE(leftAddress, rightAddress, "ge");
                default:
                    break;
            }
        }

        if (lhs->getType()->isIntegerTy(1) && rhs->getType()->isIntegerTy(1)) {
            // Two i1 values can only be compared for equality by the frontend.
            return op == BinaryOp::Equal ? ir_.CreateICmpEQ(lhs, rhs, "eq")
                                         : ir_.CreateICmpNE(lhs, rhs, "ne");
        }

        const bool floating = lhs->getType()->isFloatTy() || rhs->getType()->isFloatTy();
        if (floating) {
            lhs = asFloat(lhs);
            rhs = asFloat(rhs);
        } else {
            lhs = asInt(lhs);
            rhs = asInt(rhs);
        }

        switch (op) {
            case BinaryOp::Less: return floating ? ir_.CreateFCmpOLT(lhs, rhs, "lt") : ir_.CreateICmpSLT(lhs, rhs, "lt");
            case BinaryOp::LessEqual: return floating ? ir_.CreateFCmpOLE(lhs, rhs, "le") : ir_.CreateICmpSLE(lhs, rhs, "le");
            case BinaryOp::Greater: return floating ? ir_.CreateFCmpOGT(lhs, rhs, "gt") : ir_.CreateICmpSGT(lhs, rhs, "gt");
            case BinaryOp::GreaterEqual: return floating ? ir_.CreateFCmpOGE(lhs, rhs, "ge") : ir_.CreateICmpSGE(lhs, rhs, "ge");
            case BinaryOp::Equal: return floating ? ir_.CreateFCmpOEQ(lhs, rhs, "eq") : ir_.CreateICmpEQ(lhs, rhs, "eq");
            case BinaryOp::NotEqual: return floating ? ir_.CreateFCmpUNE(lhs, rhs, "ne") : ir_.CreateICmpNE(lhs, rhs, "ne");
            default: break;
        }
        codegenError(location, "unsupported comparison operator");
    }

    llvm::Value* emitBinary(const BinaryExpr& binary) {
        if (binary.op == BinaryOp::LogicalAnd || binary.op == BinaryOp::LogicalOr) {
            return emitShortCircuit(binary);
        }

        auto* lhs = emitExpression(*binary.left);
        auto* rhs = emitExpression(*binary.right);
        const bool lhsPointer = lhs->getType()->isPointerTy();
        const bool rhsPointer = rhs->getType()->isPointerTy();

        if (binary.op == BinaryOp::Less || binary.op == BinaryOp::LessEqual ||
            binary.op == BinaryOp::Greater || binary.op == BinaryOp::GreaterEqual ||
            binary.op == BinaryOp::Equal || binary.op == BinaryOp::NotEqual) {
            return emitComparison(binary.op, lhs, rhs, binary.location);
        }

        if (binary.op == BinaryOp::Add || binary.op == BinaryOp::Sub) {
            if (lhsPointer && rhsPointer) {
                codegenError(binary.location, binary.op == BinaryOp::Add
                    ? "cannot add two pointers" : "pointer subtraction is not supported");
            }
            if (lhsPointer || rhsPointer) {
                if (binary.op == BinaryOp::Add) {
                    if (lhsPointer) {
                        return pointerOffset(lhs, rhs, false, binary.location);
                    }
                    return pointerOffset(rhs, lhs, false, binary.location);
                }
                if (!lhsPointer) {
                    codegenError(binary.location,
                                 "cannot subtract a pointer from an integer");
                }
                return pointerOffset(lhs, rhs, true, binary.location);
            }
        } else if (lhsPointer || rhsPointer) {
            codegenError(binary.location, "pointer operands are not valid for this operator");
        }

        const bool floating = lhs->getType()->isFloatTy() || rhs->getType()->isFloatTy();
        if (binary.op == BinaryOp::Mod && floating) {
            codegenError(binary.location, "'%' requires integer operands");
        }
        if (floating) {
            lhs = asFloat(lhs);
            rhs = asFloat(rhs);
        } else {
            lhs = asInt(lhs);
            rhs = asInt(rhs);
        }

        switch (binary.op) {
            case BinaryOp::Add: return floating ? ir_.CreateFAdd(lhs, rhs, "sum") : ir_.CreateAdd(lhs, rhs, "sum");
            case BinaryOp::Sub: return floating ? ir_.CreateFSub(lhs, rhs, "diff") : ir_.CreateSub(lhs, rhs, "diff");
            case BinaryOp::Mul: return floating ? ir_.CreateFMul(lhs, rhs, "product") : ir_.CreateMul(lhs, rhs, "product");
            case BinaryOp::Div: return floating ? ir_.CreateFDiv(lhs, rhs, "quotient") : ir_.CreateSDiv(lhs, rhs, "quotient");
            case BinaryOp::Mod: return ir_.CreateSRem(lhs, rhs, "remainder");
            case BinaryOp::Less:
            case BinaryOp::LessEqual:
            case BinaryOp::Greater:
            case BinaryOp::GreaterEqual:
            case BinaryOp::Equal:
            case BinaryOp::NotEqual:
                break;
            case BinaryOp::LogicalAnd:
            case BinaryOp::LogicalOr:
                break;
        }
        codegenError(binary.location, "unsupported binary operator");
    }

    llvm::Value* emitCall(const CallExpr& call) {
        const auto found = functions_.find(call.callee);
        if (found == functions_.end()) {
            codegenError(call.location,
                         "call to undeclared function '" + call.callee + "'");
        }
        llvm::Function* callee = found->second;
        auto* signature = callee->getFunctionType();
        const auto fixedCount = signature->getNumParams();
        if (call.arguments.size() != fixedCount) {
            codegenError(call.location,
                         "function '" + call.callee + "' expects " +
                         std::to_string(fixedCount) + " arguments but " +
                         std::to_string(call.arguments.size()) + " were provided");
        }
        std::vector<llvm::Value*> arguments;
        arguments.reserve(call.arguments.size());
        for (std::size_t i = 0; i < call.arguments.size(); ++i) {
            auto* value = emitExpression(*call.arguments[i]);
            arguments.push_back(coerce(value, signature->getParamType(i), call.arguments[i]->location));
        }

        auto* instruction = ir_.CreateCall(callee, arguments);
        // Keep call-site ABI attributes (for example zeroext on a char
        // argument) consistent with the declaration.
        instruction->setAttributes(callee->getAttributes());
        return instruction;
    }

    llvm::Value* emitExpression(const Expr& expr) {
        if (const auto* literal = dynamic_cast<const LiteralExpr*>(&expr)) {
            return emitLiteral(*literal);
        }
        if (const auto* id = dynamic_cast<const IdentifierExpr*>(&expr)) {
            const auto local = context_.lookupLocal(id->name);
            if (local.isArray()) {
                return decayArray(local.address, local.address->getAllocatedType(),
                                  id->name + ".decay");
            }
            return load(local.address, local.address->getAllocatedType(),
                        id->name + ".value");
        }
        if (const auto* subscript = dynamic_cast<const SubscriptExpr*>(&expr)) {
            const auto address = emitAddress(*subscript);
            if (address.objectType->isArrayTy()) {
                return decayArray(address.address, address.objectType, "index.decay");
            }
            return load(address.address, address.objectType, "index.value");
        }
        if (const auto* unary = dynamic_cast<const UnaryExpr*>(&expr)) {
            return emitUnary(*unary);
        }
        if (const auto* binary = dynamic_cast<const BinaryExpr*>(&expr)) {
            return emitBinary(*binary);
        }
        if (const auto* call = dynamic_cast<const CallExpr*>(&expr)) {
            return emitCall(*call);
        }
        codegenError(expr.location, "unsupported expression");
    }
};

} // namespace

std::string LLVMGenerator::generate(const Program& program) const {
    return Emitter{}.generate(program);
}

} // namespace minic
