# MiniC 的 LLVM 14 代码生成

想逐步展示 Token、AST、语义、IR、汇编和独立链接，见[课程分步演示](course-demo.md)。

## 生成和运行 RV64 Linux 可执行文件

构建 MiniC 后，可以像 GCC 一样用 `-o` 指定输出：

```sh
./build-llvm/minic examples/basic.c -o basic
qemu-riscv64 ./basic
```

也接受 `minic -o basic examples/basic.c`。生成的是静态 RV64 Linux ELF（RV64GC/LP64D），没有扩展名要求。QEMU 只用于执行，不是生成 ELF 的依赖。

```sh
out="$PWD/build-llvm"
"$out/minic" -S -O0 examples/array_function.c -o "$out/array.s"
"$out/minic" -c -O2 examples/array_function.c -o "$out/array.o"
"$out/minic" "$out/array.o" -o "$out/array"
# 多文件工程也可以直接链接：minic main.c helper.c extra.o -o app
```

支持 `-O0` 至 `-O3`，默认 `-O2`。`-S` / `-c` 未指定 `-o` 时使用文件名生成 `.s` / `.o`。单独传一个源码、没有输出选项时仍只检查前端。

`minic` 先检查语义，再调用 PATH 中的 `opt-14` 验证和优化 IR、`llc-14` 生成 RV64 汇编，最后用 `riscv64-linux-gnu-as` 和 `riscv64-linux-gnu-gcc` 汇编并静态链接。因此生成可执行文件还需要 RV64 Linux 目标 libc。所有步骤通过才替换 `-o` 文件，失败不会覆盖现有目标。只想看 IR 时使用 `--emit-llvm`，它不调用交叉工具链。

只想运行、不保留 ELF 时：

```sh
./scripts/run-qemu.sh examples/basic.c
```

脚本会在 `build-llvm/` 配置并增量构建 MiniC，调用同一个 `-o` 后端，再用 QEMU 执行和清理临时文件。最小演示使用 `examples/basic.c`，预期输出 `30`（不换行），退出码为 `0`。

想在项目内使用 QEMU 而不全局安装，可把适合宿主机的 `qemu-user-static` 软件包中的 `qemu-riscv64-static` 放到 `.tools/qemu-riscv64-static`。脚本会自动找到它；`.tools/` 不受 Git 跟踪。也可以使用 PATH 中的 QEMU，或设置 `QEMU_RISCV64` 指定路径。

## 从 MiniC 源码生成 IR 和汇编

```sh
cmake -S . -B build-llvm -G Ninja -DLLVM_DIR="$(llvm-config-14 --cmakedir)"
cmake --build build-llvm
(cd build-llvm && ctest --output-on-failure)

./build-llvm/minic examples/basic.c                              # 只检查前端
./build-llvm/minic --emit-llvm examples/basic.c -o build-llvm/basic.ll
lli-14 build-llvm/basic.ll                                      # 输出 30，不换行；退出码 0
./build-llvm/minic -S examples/basic.c -o "$PWD/build-llvm/basic.s"  # RV64 汇编
```

输出 `.ll` 前，`minic` 必须通过语义检查和 LLVM 的 `verifyModule()`。生成失败不会覆盖已有的输出文件。

若想用同一份 IR 单独试验 RV32 汇编（与上面的 RV64 Linux 驱动无关）：

```sh
llvm-as-14 build-llvm/basic.ll -o build-llvm/basic.bc
llc-14 -mtriple=riscv32-unknown-elf -mattr=+m build-llvm/basic.bc -o build-llvm/basic-rv32.s
llvm-mc-14 -triple=riscv32 -mattr=+m -filetype=obj build-llvm/basic-rv32.s -o build-llvm/basic-rv32.o
```

有预处理指令或 `-I` / `-D` 时，MiniC 调用宿主 `clang-14 -E` 展开包含文件和宏，然后把结果交给自己的前端。诊断行号此时对应预处理后的文本。编译器旁的 `compat/stdio.h` 仅包含 `puts` 原型；没有自动读宿主或目标 libc 的完整头文件。交叉 GCC 只参与最终静态链接，不接收 C 源文件。

## 独立内存实验

[`tests/test_llvm.cpp`](../tests/test_llvm.cpp) 不走 MiniC 前端。它用 LLVM API 创建一个 `main`：为整数分配栈槽、写入 `10`、读取并加 `20`、写回后返回结果。

```sh
cmake --build build-llvm --target test_llvm
./build-llvm/test_llvm > build-llvm/memory.ll
llvm-as-14 build-llvm/memory.ll -o build-llvm/memory.bc
llc-14 -mtriple=riscv32-unknown-elf build-llvm/memory.bc -o build-llvm/memory.s
lli-14 build-llvm/memory.bc; echo $?  # 30（这是退出码，不是打印结果）
```

在 LLVM 14 中，`alloca i32` 的结果是 `i32*`。`load` 生成新的 SSA 值，`store` 可以多次修改同一个地址上的内容。实验里的 `ret i32` 直接由 LLVM API 构造；真实 MiniC 程序可以用 `return expr;` 生成同类指令。

## 生成器与语言约定

[`LLVMGenerator`](../src/codegen/llvm_generator.cpp) 遍历已通过语义分析的 AST。每次生成有自己的 [`CodegenContext`](../src/codegen/llvm_context.cpp)：LLVM 上下文、模块、构建器和词法作用域中的变量栈槽。语义符号表不持有 LLVM 对象；外部工具的调用放在 [`src/driver/`](../src/driver/)，不由生成器负责。

- `int` 为 `i32`，`char` 为无符号 `i8`，`float` 为 LLVM `float`。块内声明仍放在语句前；没有初始化的局部对象读取时结果未定义。
- 支持固定长度的一维局部数组、下标、数组参数衰减、一级指针、`const T *`、`&`、`*`、指针加减整数和空指针字面量 `0`。字符串以 NUL 结尾；字符串指针只读。
- 支持标量和指针参数、返回值、原型和直接调用，包括递归和跨翻译单元链接。`return expr;` 遵守与函数返回类型相同的赋值规则。只有 `int main()` / `int main(void)` 可走到结尾隐式返回 `0`。Linux shell 的 `$?` 只显示返回值的低 8 位。
- `&&` 和 `||` 用分支短路，`phi i1` 合并计算结果。暂不支持结构体、多维数组、全局变量、函数指针、可变参数或通用强制类型转换。`void` 仅用于 `(void)` 参数列表。
- `write` 调用 C `printf` 输出数值，不追加换行；`char` 输出字节数值，布尔值输出 `0` 或 `1`，浮点数以 `%.9g` 输出。带 `write` 的汇编在交叉链接时需要提供目标平台及所选 ABI 对应的 C 运行库（`printf`）；仅生成汇编不需要它。
