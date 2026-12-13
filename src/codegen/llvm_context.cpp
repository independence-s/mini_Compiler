#include "llvm_context.hpp"
#include "ast.hpp"

#include <llvm/IR/DerivedTypes.h>

#include <stdexcept>

namespace minic {

CodegenContext::CodegenContext() : module_("MiniC", context_), builder_(context_) {}

llvm::Type* CodegenContext::typeFor(const Type& type) {
    llvm::Type* element = nullptr;
    switch (type.base) {
        case DataType::Int:   element = llvm::Type::getInt32Ty(context_); break;
        case DataType::Float: element = llvm::Type::getFloatTy(context_); break;
        case DataType::Char:  element = llvm::Type::getInt8Ty(context_); break;
        case DataType::Bool:  element = llvm::Type::getInt1Ty(context_); break;
        case DataType::Error:
            throw std::logic_error("cannot lower an error type after semantic analysis");
    }
    return type.isPointer ? llvm::PointerType::get(element, 0) : element;
}

void CodegenContext::enterScope() { scopes_.emplace_back(); }

void CodegenContext::exitScope() {
    if (scopes_.empty()) {
        throw std::logic_error("unbalanced codegen scope");
    }
    scopes_.pop_back();
}

void CodegenContext::declareLocal(const VarDecl& declaration) {
    auto& scope = scopes_.back();
    if (scope.count(declaration.name) != 0) {
        throw std::logic_error("duplicate local in analyzed AST: " + declaration.name);
    }

    llvm::Type* slotType = typeFor(declaration.dataType);
    if (declaration.arraySize != 0) {
        slotType = llvm::ArrayType::get(slotType, declaration.arraySize);
    }

    auto& entry = builder_.GetInsertBlock()->getParent()->getEntryBlock();
    // Reserve storage once, even for declarations in a loop. This does not
    // initialize the slot or make its name visible outside the source block.
    llvm::IRBuilder<> entryBuilder(&entry, entry.begin());
    auto* address = entryBuilder.CreateAlloca(slotType, nullptr, declaration.name);
    scope.emplace(declaration.name,
                  LocalVariable{address, declaration.dataType, declaration.arraySize});
}

LocalVariable CodegenContext::lookupLocal(const std::string& name) const {
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        if (const auto found = scope->find(name); found != scope->end()) {
            return found->second;
        }
    }
    throw std::logic_error("undeclared local in analyzed AST: " + name);
}

} // namespace minic
