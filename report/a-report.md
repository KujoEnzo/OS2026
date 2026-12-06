# Lab5 用户程序实验报告 · A（2412695）

## 实验目标和分工

Lab5 依次补齐用户态系统调用入口、首个用户程序的装载与启动、用户进程复制，以及退出、让出 CPU、终止和回收。A 完成 Lab3 trap 迁移、模块一、模块二的启动和装载、双 GDB 跟踪，以及装载与回收的联调。`do_fork`、`do_wait`、`do_exit` 等进程管理语义由 B 接入。其中 `do_wait` 与 `do_exit` 一起维护父子关系、唤醒和资源回收。 [课程练习](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_2_1_exercises.html)

## 模块一 · 用户态系统调用

用户库按课程 ABI 把调用号放在 `a0`，参数放在 `a1` 到 `a5`，通过 `ecall` 进入 S 态。`SAVE_ALL` 把用户寄存器保存在内核栈。`trap()` 临时把入口帧登记到 `current->tf`。`exception_handler()` 对 `CAUSE_USER_ECALL` 先把保存的 `epc` 加 4，再调用 `syscall()`。分发表检查完整的 XLEN 调用号及对应槽位，对空槽位和越界调用返回 `-E_INVAL`，并把处理结果写回帧里的 `a0`。`sys_wait` 检查结果缓冲区的可写范围，`sys_exec` 进一步验证传入的名称和程序映像。

Lab3 的恢复顺序保留了先处理 `sstatus`、`sepc`，再恢复通用寄存器，最后恢复 `sp` 的做法。Lab5 按 `SPP` 设置 `sscratch`。返回 S 态时清零，返回 U 态时保存内核栈顶，供下次 trap 切栈。用户程序的非系统调用异常由退出路径收束，内核定时器继续设置下一次时钟并发出重调度请求。

## 模块二 · 启动和 ELF 装载

`proc_init()` 先准备 `idleproc` 和进程表，然后通过 `kernel_thread()` 建立运行 `init_main()` 的内核线程。`init_main()` 创建 `user_main()` 并等待回收。`user_main()` 选中嵌入镜像的用户 ELF，传给 `kernel_execve()`。后者在内核栈顶准备 trapframe，成功装载后用 `forkrets()` 进入公共异常返回路径，最终执行 `sret`。

`load_icode()` 检查 ELF 头、程序头与段边界，用段标志设置 VMA 和页表权限，将文件内容复制到对应用户虚拟地址，把 BSS 和页内其余字节清零。用户栈底留一页保护页，其余用户栈页在装载时建立。所有映射成功后才把新地址空间交给当前进程，并在切换页表之后回收旧地址空间。`do_execve()` 先在旧地址空间验证名称和映像，并复制进程名。用户态传入的镜像地址在装载过程中保持有效，加载失败时原程序可以处理错误。新 trapframe 保存 ELF 入口、`USTACKTOP`，以及允许 `sret` 进入 U 态的状态位。

用户 ELF 在构建时按 `tools/user.ld` 链接，接着由 `Makefile` 作为二进制数据链接进内核镜像。QEMU 把镜像放入内存后，原始 ELF 字节已经在内核映像中。随后 `load_icode()` 按程序头把 ELF 段映射到该进程的用户地址空间。常见操作系统通过文件系统读取或按需映射可执行文件。Lab5 使用嵌入方式，是因为当前实验阶段需要在文件系统就绪前验证进程启动和地址空间切换。

## 双 GDB 实测

用 WSL 中带调试符号的 QEMU 6.2.0，宿主 `gdb` 在 QEMU 实现处跟踪，`gdb-multiarch` 通过同一 QEMU 的远程调试端口观察 uCore。目标是 `hello` 中会正常返回的 `getpid()`。客户机侧先加载内核符号，再用 `add-symbol-file obj/__user_hello.out` 加载用户符号。地址以本次构建为准。

| 客户机观测点 | 实际值 |
| --- | --- |
| `ecall` 前 | `pc=0x800096`，`a0=18`，`sp=0x7fffffe0` |
| `__alltraps` 入口 | `pc=0xffffffffc0200e70`，`scause=8`，`sepc=0x800096` |
| `sret` 前 | `pc=0xffffffffc0200f40`，`sepc=0x80009a`，`a0=2`，`sscratch=0xffffffffc04d4000` |
| 恢复用户指令 | `pc=0x80009a`，`a0=2`，`sp=0x7fffffe0` |

宿主侧命中 `trans_ecall` 和 `trans_sret`。QEMU 的 TCG 把两条指令译入翻译块。`trans_ecall` 生成异常，运行时的 `riscv_cpu_do_interrupt()` 以源特权级 `0` 识别 U 态调用，检查异常委托并进入 `stvec`。`trans_sret` 生成对 `helper_sret()` 的调用。运行时记录到 `priv=1`、`SPP=0` 和 `sepc=0x80009a`。Lab2 的双 GDB 观测的是访存地址翻译，访存指令同样经 TCG 翻译，实际页表遍历由内存访问触发。 [课程调试要求](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_4_gdb_ecall.html) · [宿主日志](logs/lab5-a/gdb-qemu-host.log) · [客户机日志](logs/lab5-a/gdb-ucore-guest.log)

在 `ecall` 处直接 `si` 时，客户机调试器停在后继用户指令，错过了第一条 trap 指令。把下一停点改为带 `scause` 和 `sepc` 条件的 `__alltraps` 硬件断点，再在 `sret` 与返回目标地址分别设断点，四个观测点均已记录。

## 验证、实际问题与修正

| 验证 | 结果 |
| --- | --- |
| Lab5 骨架与 A 目标文件 | 骨架的 syscall 分发表引用了尚未定义的处理函数。完成后，A 涉及的目标文件全部编译成功。 |
| `hello` | 首个用户程序执行、输出、返回 PID 2 并通过回收检查。 |
| `testbss` | 4 MiB BSS 初始为零，用户程序可以读写，随后故意访问数组外触发用户异常，最终通过空闲页数量检查。 |
| `pgdir` | 用户侧看到代码的 `ur-x` 与栈的 `urw-` 页属性。 |
| 用户态 `exec` 探针 | 错误 ELF 和不支持的机器类型均返回 `-E_INVAL_ELF`，旧程序继续运行。随后合法 ELF 被装载，以相同 PID 2 运行 `hello`。 |
| 完整 `make grade GDB=gdb-multiarch` | A 分支上的尝试停在 B 负责的 Lab2 分配器回填，报 `free_list` 和 `nr_free` 未声明，退出码 `2`。 |

启动测试用的是临时联调副本。它复用了仓库 Lab4 的分配器和调度逻辑，补上启动测试所需的最小内核线程、退出和等待依赖，并注入课程检查。副本中的临时进程函数、评测注入和探针没有进入分支。日志里的 `[Test Process Control] PASS` 是临时副本输出。 [编译日志](logs/lab5-a/final-a-objects.log) · [正式评测尝试](logs/lab5-a/official-grade-a.log)

`testbss` 首轮能运行用户代码，但在 `init_main()` 的空闲页数量断言失败。`exit_range()` 只根据本次 VMA 覆盖到的子表判断父页表是否可释放，可能使同级其他子表无法被后续遍历回收。每次检查整个父页表后再决定释放，原测试随后通过。另一个在实现中从骨架识别到的问题是，用户包装使用可变参数读取未传入的槽位，还用 `sd` 写入 `int` 局部对象。改为显式参数寄存器及 XLEN 返回值后，通过真实 `ecall` 验证了系统调用和返回值。 [回收修复前](logs/lab5-a/testbss-red.log) · [回收修复后](logs/lab5-a/testbss-qemu.log) · [用户 exec](logs/lab5-a/a_exec_probe-qemu.log)

## OS 原理对照

| OS 原理 | 本实验的对应实现 |
| --- | --- |
| 特权级与受控入口 | `ecall`、trapframe、`sret` 实现 U/S 态往返。参数与返回值由实验 ABI 约定。 |
| 进程映像和上下文 | ELF 的段对应 VMA 与页表映射，trapframe 提供首次执行的 PC、SP 和状态，页表切换建立独立地址空间。 |
| 生命周期与资源管理 | 内核线程引导用户进程，父进程等待并回收已结束的子进程。按页回收和 PCB 回收分别在相应阶段完成。 |

本实验没有覆盖完整文件系统加载、按需调页、信号处理、多核调度和常用运行库的进程启动协议。 [报告要求](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_5_lab_requirement.html)
