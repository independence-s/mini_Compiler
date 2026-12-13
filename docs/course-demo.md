# 课程演示：从 C 源码到 RV64 可执行文件

在 WSL 的项目根目录运行。构建 `minic` 需要 C++17 编译器、CMake、Ninja 和 LLVM 14 开发包；生成与运行 RV64 程序还需要 `opt-14`、`llc-14`、GNU RV64 交叉汇编器/GCC、目标 libc 和用户态 QEMU。项目不随源码分发这些工具。

```sh
cmake -S . -B build-llvm -G Ninja -DLLVM_DIR="$(llvm-config-14 --cmakedir)"
cmake --build build-llvm --target minic
out="$PWD/build-llvm"
```

下面使用绝对输出路径：当前 RV64 驱动在 `-o` 指向相对的子目录时，创建临时工作目录可能失败。

## 1. 查看词法、语法和语义

```sh
"$out/minic" examples/basic.c
"$out/minic" examples/type_error.c  # 故意失败：把 float 赋给 int
```

第一条打印 Token 表、AST 和 `Semantic analysis passed!`，不会生成文件。第二条也能打印 AST，但会在语义分析阶段报错并返回非零。答辩时可以用来说明「语法正确」不等于「语义正确」。

## 2. 生成并查看 LLVM IR

```sh
"$out/minic" --emit-llvm examples/basic.c -o "$out/basic.ll"
less "$out/basic.ll"
lli-14 "$out/basic.ll"
```

`basic.ll` 是 MiniC 根据 AST 生成的原始 IR，没有跑优化。可在其中找 `alloca`、`store`、`load` 和条件分支。`lli-14` 验证运行结果：打印 `30`（不换行）。完成这一步就有课程要求的中间代码产物，无需链接 RV64 libc。

若要单独展示 LLVM 的优化，可以执行 `opt-14 -S -passes='default<O2>' "$out/basic.ll" -o "$out/basic.O2.ll"`，再比较两个文件。这个例子会把常量计算和分支简化为直接输出 `30`。

## 3. 用 MiniC 编译到汇编，停在 `.s`

```sh
"$out/minic" -S -O2 examples/basic.c -o "$out/basic.s"
less "$out/basic.s"
```

到此只生成可读的 RV64 汇编，没有 `.o`，也没有 ELF。MiniC 自行完成前端与 IR 生成，再调用 LLVM 的 `opt-14` 和 `llc-14`。在这个例子里，汇编里能看到 `li a1, 30`，随后调用 `printf`。

## 4. 离开 MiniC，手动汇编、链接和运行

```sh
# 汇编：.s → .o（含机器指令的可重定位目标文件）
riscv64-linux-gnu-as -march=rv64gc -mabi=lp64d "$out/basic.s" -o "$out/basic.o"

# 链接：.o + 启动代码和目标 libc → RV64 Linux ELF
riscv64-linux-gnu-gcc -static -march=rv64gc -mabi=lp64d "$out/basic.o" -o "$out/basic"

file "$out/basic.o" "$out/basic"
# 若使用项目本地的静态 QEMU：
./.tools/qemu-riscv64-static "$out/basic"
# 若系统装有 QEMU，可改用：qemu-riscv64 "$out/basic"
```

交叉 GCC 在这里接收 `.o`，只驱动链接，不重新编译 C 源码。`file` 能区分 `.o` 的 `relocatable` 和 ELF 的 `executable`；QEMU 输出 `30`。报告可分别截图：Token/AST/语义、`.ll`、`.s`、ELF 类型和运行结果。

日常用法仍然不变：`"$out/minic" examples/basic.c -o "$out/basic"` 一次完成编译、汇编和链接；`./scripts/run-qemu.sh examples/basic.c` 还能直接运行。
