#ifndef MINIC_LLVM_GENERATOR_HPP
#define MINIC_LLVM_GENERATOR_HPP

#include <string>

namespace minic {

class Program;

class LLVMGenerator {
public:
    // The program must have passed semantic analysis. Returns verified LLVM IR.
    std::string generate(const Program& program) const;
};

} // namespace minic

#endif
