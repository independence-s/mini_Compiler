# MiniC Compiler

一个用 C++17 编写的教学编译器。它将 MiniC 源程序依次经过词法分析、语法分析和语义检查，生成由 **LLVM 14** 验证的 IR。可以用 `lli-14` 运行 IR，也可以用 `llc-14` 生成 RISC-V 汇编。

## 快速开始

已验证环境：WSL2 / Ubuntu 22.04.5 LTS、GCC 11.4、CMake 3.22、Ninja 1.10、LLVM 14.0.0。构建需要 LLVM 14 开发包及 C/C++ 编译器；仅安装 `clang` 不足以提供 LLVM 的 C++ 头文件和 CMake 配置。

```sh
cmake -S . -B build-llvm -G Ninja -DLLVM_DIR="$(llvm-config-14 --cmakedir)"
cmake --build build-llvm
ctest --test-dir build-llvm --output-on-failure

./build-llvm/minic examples/basic.c                            # 查看 Token、AST 和语义检查
./build-llvm/minic --emit-llvm examples/basic.c -o build-llvm/basic.ll
lli-14 build-llvm/basic.ll                                    # 输出 30，不换行
llc-14 -mtriple=riscv32-unknown-elf -mattr=+m build-llvm/basic.ll -o build-llvm/basic.s
```

## 当前范围

- 支持 `int`、`char`、`float` 局部变量、嵌套作用域、赋值、算术、比较和逻辑短路，以及 `if/else`、`while` 和 `write(expr)`。
- 源程序只有一个 `int main()`，没有显式 `return`，正常结束时返回 `0`。MiniC 不是完整的 C 或 SysY。
- `write` 通过 C `printf` 输出；含 `write` 的 RISC-V 程序需要目标平台的 C 运行库才能链接运行。生成汇编本身不依赖目标运行库。

更多见 [LLVM 内存实验、生成器结构与验证流程](docs/llvm-codegen.md)。
