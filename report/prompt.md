# Lab5 A（2412695）提示词记录

## 本次会话中的用户指令

1. 提供 [Lab5 指导书](http://oslab.mobisys.top/lab2026/_book/lab5) 并要求“进行Lab5的双人分工”。
2. “在本机完成A的部分，学号2412695。工作目录在WSL的OS2026”
3. 补充 [小组仓库](https://github.com/KujoEnzo/OS2026)，并说明忘记同步本地。

## 从指令细化出的实现 spec

| 工作 | 可核对的要求 | 实现时使用的上下文 |
| --- | --- | --- |
| 模块一 | U 态 `ecall` 经过 trap 和调用号检查，返回前推进 EPC。S/U 态分别恢复栈和寄存器。 | 官方 `trapentry.S`、`trap.c`、`syscall.c`、用户 ABI、Lab3/Lab4 迁移版本与课程 `Test Syscall`。 |
| 模块二 | 内核线程能启动首个用户 ELF。段和 BSS 内容正确，栈与权限正确。失败能回收临时资源，旧程序可以处理 `exec` 失败。 | 官方 `proc.c`、`vmm.c`、`tools/user.ld`、ELF 头定义和 Lab4 启动基线，以及 `hello`、`testbss`、`pgdir` 与 `exec` 探针。 |
| 双 GDB | 记录一次有返回值的系统调用，从 U 态指令到 S 态入口，再到恢复后的用户地址，解释 TCG 的角色。 | 客户机与宿主独立符号、QEMU 6.2.0 的 RISC-V 翻译和 trap 源码、实际调试输出。 |

细化过程由本次 Codex 会话完成。首先按讲义和本地接口确定函数所有权及可观察结果，再在骨架上验证缺失实现，最后逐项复测。使用 AI 排查的两个具体问题是 `testbss` 退出后的空闲页断言、以及 GDB 单步跨过 `ecall` 后何处设置断点。故障现象、修正和原始输出见[实验报告](report.md)。
