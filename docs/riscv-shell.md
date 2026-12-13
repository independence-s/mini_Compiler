# 在 RISC-V Alpine 终端使用 MiniC

在已配置的 WSL 项目目录执行：

```sh
./scripts/enter-riscv.sh
```

已打开旧会话时，先 `exit`，再重新进入，让 `mini_compiler` 命令生效。进入后，`uname -m` 应显示 `riscv64`。

## 用自己的编译器

用 `vi demo.c` 写一个 MiniC 程序（按 `i` 输入，按 `Esc` 后输入 `:wq` 保存）：

```c
int main() {
    write(12345);
    return 42;
}
```

在同一个终端编译并运行：

```sh
mini_compiler demo.c -o demo
./demo; echo " 退出码：$?"
```

`write` 输出 `12345`（不换行）；`return 42;` 设置进程退出码，`$?` 读到 `42`。

`mini_compiler` 调用宿主的 `build-llvm/minic`，不是 GCC 的别名。编辑和运行都可以留在 RISC-V 终端；MiniC 和 LLVM 工具在 WSL 宿主执行，生成的 RV64 ELF 由 QEMU 运行。如果还没构建 MiniC，请回到 WSL，按 [README 的构建步骤](../README.md#快速开始)操作。

## 用 `puts` 运行简单的 C 程序

例如用 `vi hello_demo.c` 输入下面的源码，原有的 `hello.c` 可以保留：

```c
#include <stdio.h>

int main(void) {
    puts("Hello, RISC-V!");
    return 0;
}
```

按 `Esc`，输入 `:wq` 并回车保存，然后仍在 RISC-V 终端运行：

```sh
mini_compiler hello_demo.c -o hello_demo && ./hello_demo
exit
```

预期输出 `Hello, RISC-V!`。这里的 `<stdio.h>` 是项目随附的最小兼容头，只声明 `puts`；复杂的标准 C 程序仍可用 Alpine 的 `gcc`。`exit` 返回 WSL。终端里的 `/root` 对应项目的 `.tools/riscv64-rootfs/root/`，下次进入时文件还在。

此入口使用项目本地的 `.tools/proot`、`.tools/qemu-riscv64-static` 和 `.tools/riscv64-rootfs/`。已验证的环境是静态 PRoot 5.5.0、QEMU 8.2.2、Alpine 3.23.8 riscv64，并装有官方 `gcc` 和 `musl-dev` 包。这些下载和安装产物不进 Git，新克隆的项目不自带它们。

这是 QEMU 用户态模拟，使用 WSL 的内核，不是完整虚拟机，也不是安全沙箱。PRoot 会通过 `/host-rootfs` 暴露当前 WSL 用户能访问的宿主文件，请只运行自己信任的代码。若只想编译 MiniC 样例并执行，仍可用 `./scripts/run-qemu.sh examples/basic.c`，不需要进入 Alpine。
