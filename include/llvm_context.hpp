#ifndef MINIC_LLVM_CONTEXT_HPP
#define MINIC_LLVM_CONTEXT_HPP

#include "ast.hpp"

#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace minic {

// A source-level local object. Arrays keep their element type in `type` and
// their extent in `arraySize`; a scalar/pointer object has arraySize == 0.
struct LocalVariable {
    llvm::AllocaInst* address = nullptr;
    Type type;
    std::size_t arraySize = 0;

    bool isArray() const { return arraySize != 0; }
};

// Mutable state owned by one generation, not by the semantic analyzer.
class CodegenContext {
public:
    CodegenContext();

    llvm::Module& module() { return module_; }
    llvm::IRBuilder<>& builder() { return builder_; }

    // LLVM representation used for a source type. Pointer depth is one, and
    // const-qualification deliberately does not change the LLVM type.
    llvm::Type* typeFor(const Type& type);

    void enterScope();
    void exitScope();
    void declareLocal(const VarDecl& declaration);
    LocalVariable lookupLocal(const std::string& name) const;

private:
    llvm::LLVMContext context_;
    llvm::Module module_;
    llvm::IRBuilder<> builder_;
    std::vector<std::unordered_map<std::string, LocalVariable>> scopes_;
};

} // namespace minic

#endif
