#ifndef MINIC_LLVM_CONTEXT_HPP
#define MINIC_LLVM_CONTEXT_HPP

#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace minic {

struct VarDecl;

// Mutable state owned by one generation, not by the semantic analyzer.
class CodegenContext {
public:
    CodegenContext();

    llvm::Module& module() { return module_; }
    llvm::IRBuilder<>& builder() { return builder_; }

    void enterScope();
    void exitScope();
    void declareLocal(const VarDecl& declaration);
    llvm::AllocaInst* lookupLocal(const std::string& name) const;

private:
    llvm::LLVMContext context_;
    llvm::Module module_;
    llvm::IRBuilder<> builder_;
    std::vector<std::unordered_map<std::string, llvm::AllocaInst*>> scopes_;
};

} // namespace minic

#endif
