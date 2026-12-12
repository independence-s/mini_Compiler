#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/raw_ostream.h>

using namespace llvm;

int main() {
    LLVMContext context;
    Module module("MiniC_Memory_Test", context);
    Type* i32 = Type::getInt32Ty(context);
    FunctionType* functionType = FunctionType::get(i32, false);
    Function* function = Function::Create(
        functionType, Function::ExternalLinkage, "main", module);
    BasicBlock* entry = BasicBlock::Create(context, "entry", function);
    IRBuilder<> builder(entry);

    // int a;
    AllocaInst* a = builder.CreateAlloca(i32, nullptr, "a");

    // a = 10;
    builder.CreateStore(ConstantInt::get(i32, 10), a);

    // a = a + 20;
    Value* oldValue = builder.CreateLoad(i32, a, "a.value");
    Value* result = builder.CreateAdd(oldValue, ConstantInt::get(i32, 20), "result");
    builder.CreateStore(result, a);

    // return a;
    Value* finalValue = builder.CreateLoad(i32, a, "final.value");
    builder.CreateRet(finalValue);

    // verifyModule returns true on error.
    if (verifyModule(module, &errs())) {
        errs() << "LLVM IR verification failed!\n";
        return 1;
    }

    module.print(outs(), nullptr);
    return 0;
}
