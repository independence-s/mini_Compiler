#include "llvm_context.hpp"
#include "ast.hpp"

#include <stdexcept>

namespace minic {
namespace {

llvm::Type* lowerType(llvm::LLVMContext& context, DataType type) {
    switch (type) {
        case DataType::Int:   return llvm::Type::getInt32Ty(context);
        case DataType::Float: return llvm::Type::getFloatTy(context);
        case DataType::Char:  return llvm::Type::getInt8Ty(context);
    }
    throw std::logic_error("unknown MiniC variable type");
}

} // namespace

CodegenContext::CodegenContext() : module_("MiniC", context_), builder_(context_) {}

void CodegenContext::enterScope() { scopes_.emplace_back(); }

void CodegenContext::exitScope() { scopes_.pop_back(); }

void CodegenContext::declareLocal(const VarDecl& declaration) {
    auto& scope = scopes_.back();
    if (scope.count(declaration.name) != 0) {
        throw std::logic_error("duplicate local in analyzed AST: " + declaration.name);
    }
    auto& entry = builder_.GetInsertBlock()->getParent()->getEntryBlock();
    // Reserve storage once, even for declarations in a loop. This does not
    // initialize the slot or make its name visible outside the source block.
    llvm::IRBuilder<> entryBuilder(&entry, entry.begin());
    auto* address = entryBuilder.CreateAlloca(lowerType(context_, declaration.dataType),
                                              nullptr, declaration.name);
    scope.emplace(declaration.name, address);
}

llvm::AllocaInst* CodegenContext::lookupLocal(const std::string& name) const {
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        if (const auto found = scope->find(name); found != scope->end()) {
            return found->second;
        }
    }
    throw std::logic_error("undeclared local in analyzed AST: " + name);
}

} // namespace minic
