# MiniC 的 LLVM 14 代码生成

## 从 MiniC 源码生成 IR 和汇编

```sh
cmake -S . -B build-llvm -G Ninja -DLLVM_DIR="$(llvm-config-14 --cmakedir)"
cmake --build build-llvm
(cd build-llvm && ctest --output-on-failure)

./build-llvm/minic examples/basic.c                              # 只检查前端
./build-llvm/minic --emit-llvm examples/basic.c -o build-llvm/basic.ll
lli-14 build-llvm/basic.ll                                      # 输出 30，不换行；退出码 0
llvm-as-14 build-llvm/basic.ll -o build-llvm/basic.bc
llc-14 -mtriple=riscv32-unknown-elf -mattr=+m build-llvm/basic.bc -o build-llvm/basic.s
llvm-mc-14 -triple=riscv32 -mattr=+m -filetype=obj build-llvm/basic.s -o build-llvm/basic.o
```

输出 `.ll` 前，`minic` 必须通过语义检查和 LLVM 的 `verifyModule()`。生成失败不会覆盖已有的输出文件。

## 独立内存实验

[`tests/test_llvm.cpp`](../tests/test_llvm.cpp) 不走 MiniC 前端。它用 LLVM API 创建一个 `main`：为整数分配栈槽、写入 `10`、读取并加 `20`、写回后返回结果。

```sh
cmake --build build-llvm --target test_llvm
./build-llvm/test_llvm > build-llvm/memory.ll
llvm-as-14 build-llvm/memory.ll -o build-llvm/memory.bc
llc-14 -mtriple=riscv32-unknown-elf build-llvm/memory.bc -o build-llvm/memory.s
lli-14 build-llvm/memory.bc; echo $?  # 30（这是退出码，不是打印结果）
```

在 LLVM 14 中，`alloca i32` 的结果是 `i32*`。`load` 生成新的 SSA 值，`store` 可以多次修改同一个地址上的内容。实验里的 `ret i32` 是直接构造的 IR，不表示 MiniC 源语法支持 `return`。

## 生成器与语言约定

[`LLVMGenerator`](../src/llvm_generator.cpp) 遍历已通过语义分析的 AST。每次生成有自己的 [`CodegenContext`](../src/llvm_context.cpp)：LLVM 上下文、模块、构建器和词法作用域中的变量栈槽。语义符号表不持有 LLVM 对象。

- 局部变量：`int` 为 `i32`，`char` 为无符号 `i8`，`float` 为 LLVM `float`。声明不初始化局部变量；读取未赋值变量的结果未定义。
- `&&` 和 `||` 用分支短路，`phi i1` 合并计算结果。现有 MiniC 语法没有 `return`，`main` 正常结束时隐式返回 `0`。
- `write` 调用 C `printf` 输出数值，不追加换行；`char` 输出字节数值，布尔值输出 `0` 或 `1`，浮点数以 `%.9g` 输出。带 `write` 的汇编在交叉链接时需要提供目标平台及所选 ABI 对应的 C 运行库（`printf`）；仅生成汇编不需要它。
