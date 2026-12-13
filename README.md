# MiniC Compiler

一个用 C++17 编写的教学编译器，支持常见的简单 C 程序。MiniC 自己完成词法、语法、语义分析和 IR 生成，再用 **LLVM 14** 为 RV64 Linux 生成代码。

## 像 GCC 一样生成 Linux 程序

构建 MiniC 后，用 `-o` 指定可执行文件名：

```sh
./build-llvm/minic examples/hello.c -o hello
qemu-riscv64 ./hello  # 输出 Hello
```

`hello` 是静态链接的 RV64 Linux ELF，不需要 `.exe` 后缀。在 x86-64 WSL 上用 QEMU 运行它。只想编译并执行、不保留可执行文件时，可以用 `./scripts/run-qemu.sh examples/basic.c`。

生成可执行文件需要下节的 LLVM 14 环境，以及 RV64 Linux 交叉工具链（GNU 汇编器、GCC 和目标 libc）。如果不想全局安装 QEMU，可将用户态静态版放在项目的 `.tools/qemu-riscv64-static`，运行脚本会自动找到它。这个二进制不随源码提交。详见 [QEMU 运行说明](docs/llvm-codegen.md#生成和运行-rv64-linux-可执行文件)。

## 在 RISC-V 终端里使用 MiniC

已配置本地 Alpine 的工作区可运行 `./scripts/enter-riscv.sh`，进入后用 `vi` 写 C，再用 `mini_compiler demo.c -o demo` 编译并执行 `./demo`。参见 [RISC-V 终端练习](docs/riscv-shell.md)。

## 快速开始

已验证环境：WSL2 / Ubuntu 22.04.5 LTS、GCC 11.4、CMake 3.22、Ninja 1.10、LLVM 14.0.0。构建需要 LLVM 14 开发包及 C/C++ 编译器；仅安装 `clang` 不足以提供 LLVM 的 C++ 头文件和 CMake 配置。

```sh
cmake -S . -B build-llvm -G Ninja -DLLVM_DIR="$(llvm-config-14 --cmakedir)"
cmake --build build-llvm
ctest --test-dir build-llvm --output-on-failure

out="$PWD/build-llvm"
"$out/minic" examples/basic.c                                     # Token、AST、语义检查
"$out/minic" --emit-llvm examples/basic.c -o "$out/basic.ll"        # 原始 LLVM IR
"$out/minic" -S examples/basic.c -o "$out/basic.s"                 # RV64 汇编，不汇编或链接
```

想让编译器停在汇编，再手动汇编、链接和运行？见[课程分步演示](docs/course-demo.md)。

## 项目结构

| 路径 | 职责 |
| --- | --- |
| [`src/frontend/`](src/frontend/) | 词法分析、语法分析、AST、符号表和语义检查。不依赖 LLVM。 |
| [`src/codegen/`](src/codegen/) | 用 LLVM API 把通过语义检查的 AST 转为 IR。 |
| [`src/driver/`](src/driver/) | `minic` 命令的参数和阶段调度；按需调用预处理、LLVM 优化/后端及 GNU 汇编、链接工具。 |
| [`include/`](include/) | 各阶段的 C++ 头文件。 |
| [`examples/`](examples/)、[`tests/`](tests/) | 示例程序与回归测试。 |
| [`scripts/`](scripts/)、[`compat/`](compat/) | QEMU / Alpine 使用脚本及最小兼容头。 |

编译到汇编的边界是 `minic -S`：前端 → LLVM IR → RV64 `.s`。汇编和链接是之后独立的步骤，也可由 `minic` 驱动代为执行。

## 当前范围

- 支持普通函数、原型和跨文件调用，以及局部 `int`、`float`、`char`、一维数组、一级指针和字符串。保留 `if/else`、`while`、`return` 和教学用的 `write(expr)`。
- `-S` 生成汇编，`-c` 生成目标文件，`-O0` 到 `-O3` 选择优化级别（默认 `-O2`）。链接时可以混用多个 `.c` 和 `.o` 文件。
- 使用 `clang-14` **仅做预处理**，支持 `#include` 和 `-I` / `-D`。自带的最小 `<stdio.h>` 只声明 `puts`，链接时调用目标 libc。MiniC 不是完整的 ISO C 编译器，也不能直接解析任意系统头文件。

更多见 [LLVM 内存实验、生成器结构与验证流程](docs/llvm-codegen.md)。
