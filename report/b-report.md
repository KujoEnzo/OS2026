# Lab5 B 实验报告：进程复制、退出与回收

成员：田茂炜，2412784。日期：2026-12-06。

## 基线与职责

基于 [小组 lab5 提交 f6129d1](https://github.com/KujoEnzo/OS2026/commit/f6129d1dcf81f64f2be0ac6d36afa4b4b5fb16b1)，在本地 `codex/lab5-b-process` 完成 B 部分。Git 直连失败后通过 GitHub 接口取得文件；全部文件、目录树及原始提交通过 Git SHA 校验，并恢复为同一提交上的本地分支。

B 负责模块三、模块四及模块二的 `do_wait`，并回填 Lab2/Lab4。A 的 `alloc_proc`、`kernel_thread`、`proc_init`、启动及 ELF 装载函数保留，`exit_range` 中 A 的回收修复也保留。没有以旧实验整目录覆盖 Lab5。

接口约定：`proc->pgdir` 是物理地址，`mm->pgdir` 是内核虚拟地址；A 的清零初始化使退出码、等待状态及亲属指针获得确定初值；子进程完整初始化后才加入进程表、变为可运行。`context` 按 RV64 保存 `ra/sp/s0…s11`。

## 实现规格

| 函数 | 成功行为与资源所有权 | 失败行为 |
| --- | --- | --- |
| `do_fork` | 分配 PCB、内核栈和 mm；父返回子 PID，子现场 `a0=0` | 上限返回 `-E_NO_FREE_PROC`；内存不足返回 `-E_NO_MEM`；失败对象不进入进程表 |
| `copy_mm` | 内核线程无用户 mm；CLONE_VM 增加共享 mm 引用；普通 fork 新建 mm/页表 | 清理已复制映射、页表根和 VMA/mm，再交由 do_fork 释放栈及 PCB |
| `dup_mmap` | 复制 VMA 范围、属性及已映射页；先登记 VMA 再复制页面 | 部分结果留在新 mm 中，由调用者统一回滚 |
| `copy_range` | 分配独立物理页、复制整页并保留叶项 U/R/W/X；空洞保持无映射 | 尚未挂入的新页就地释放；已经挂入的页由上层清理 |
| `do_exit` | 释放用户 mm，保存退出码，置 ZOMBIE，唤醒父进程并向 init 移交子女 | 引用归零才释放 mm；内核栈和 PCB 留给父进程；idle/init 不允许退出 |
| `do_wait` | PID 0 等任意孩子，正 PID 等指定孩子；写退出码、摘链、释放栈和 PCB | 非子进程、负 PID、无孩子返回 `-E_BAD_PROC`；无效结果缓冲区返回 `-E_INVAL` |
| `do_yield` | 设置 need_resched，交由返回用户态前的 trap 路径调度 | 保留现场供后续恢复 |
| `do_kill` | 标记 PF_EXITING，唤醒可中断等待目标，延迟执行退出 | 无此 PID 返回 `-E_INVAL`；已经标记返回 `-E_KILLED` |

### 创建与地址空间复制

`do_fork` 依次初始化 PCB、父进程、内核栈、mm 和 trapframe。`copy_thread` 将 trapframe 放到子进程自己的栈顶，复制系统调用现场，将 `a0` 改为 0，保留用户栈地址；内核线程使用新内核栈。首次调度经 `forkret/forkrets` 和 A 的异常返回路径恢复现场，进入原用户指令的后继位置。父进程的 PID 返回值由 A 的 syscall 分发写回父 trapframe。

普通 fork 为每个有效用户页分配新物理页，复制代码、数据、BSS 和栈的当时内容。VMA 描述范围，页表描述实际存在的页；因此不能将保护页和其他空洞复制成有效映射。CLONE_VM 共享整个 mm，只增加引用计数。

普通 fork 当前采用立即复制。若扩展 COW，需要将双方可写页设为只读、设置软件标记并增加页引用；写缺页时再复制，或在仅剩一个引用时恢复写权限，同时处理 TLB 和退出引用。本次没有实现 COW。

### 退出、等待、唤醒与调度

退出分两阶段。`do_exit` 先切回启动页表并刷新 TLB，再解除用户 mm 引用；最后一个引用退出时释放用户页、各级页表及 mm。当前进程仍运行于自己的内核栈，所以此时只置 ZOMBIE、保存退出码和调度，不能释放自身内核栈。

`do_wait` 在关闭本 CPU 中断的区间检查子进程。找到僵尸后复制退出码，移除 PID 哈希链、全局链和兄弟链，释放栈及 PCB。若仍有活孩子，则原子地设置 `PROC_SLEEPING/WT_CHILD` 并调度，防止检查完毕与入睡之间漏掉退出唤醒。恢复后重新扫描；若自己已被 kill，则执行 `do_exit(-E_KILLED)`。结果缓冲区同时检查 VMA 写权限和实际叶页表，避免向未映射保护页写入导致内核异常。

退出进程的所有孩子接到 init 的孩子链，更新 parent/yptr/optr；被接管的僵尸需要回收时唤醒 init。`waitkill` 验证父进程在等待中被终止、剩余孩子由 init 接管的路径。`spin` 中的子进程不主动调用系统调用，也会在时钟中断返回用户态前处理 PF_EXITING。

保留 Lab4 的轮转扫描调度；使用 Lab5 的 `wakeup_proc` 清除等待状态。以上临界区基于单核实验模型，本地关中断不能替代多核锁。

## 实际问题与修正

1. **基础依赖缺失。** 迁移本地 Lab4 已验证的 Best-Fit 分配器、DTB 物理内存初始化、页映射、idle/proc_run、schedule 和 switch_to。保留 Lab5 对外的 `default_pmm_manager` 名称及原有分配器自检；按头文件将 free_area 定义为外部链接。
2. **工具链兼容。** GCC 14 拒绝 `kva2page` 的整数实参，补上指针转换；默认架构缺少 A 装载路径使用的 fence.i，Makefile 明确指定 `-march=rv64gc -mabi=lp64d`。
3. **开启分页后无内核输出。** 启动页表仅有高地址映射，切换 satp 时仍执行的物理 PC 无映射。迁移 Lab4 的 root[2] 恒等映射，root[511] 继续映射高地址内核。[首次启动日志](logs/lab5-b/exit-first-qemu.log) 仅有固件输出。
4. **Sv39 非叶项保留位。** 原 `get_pte` 为非叶项设置 U，当前 QEMU 实际访存失败。迁移 Lab4 的 `ptd_create`，并把要求非叶 U=1 的旧自检纠正为 U/A/D 全零，叶项用户权限检查仍保留。官方评分文件的断言没有调整。
5. **多进程结束后的空闲页断言。** 首轮 forktest 已输出 pass，但最终空闲页检查失败，forktree 也复现。SLOB 把完全空闲的页留在空闲块链中，fork 扩大缓存后没有归还物理页。现在合并空闲块后归还按页对齐的完整页，并保留首尾部分页。slob_alloc 刚取得的新页以 `size == PAGE_SIZE` 插入，需保留供紧接着的分配使用。[修复前](logs/lab5-b/forktest-red-qemu.log) → [修复后](logs/lab5-b/forktest-qemu.log)。专项进行四轮、每轮 64 个不同大小对象的交错释放、存活数据逐字节检查及每轮页数恢复检查。
6. **除零用例受优化影响。** `1 / zero` 属于 C 未定义行为，当前编译器输出 0。用例改为显式 RISC-V divw，真实输出 `value is -1.`，之后原有的用户 panic 保留。判分规则未改。
7. **评分等待旧入口。** 原脚本等待 readline，成功的 Lab5 init 进入调度循环，导致每项等到 CPU 时间上限。新增 grade_gdb.py 启动真实 GDB；观察原有 `init check memory pass.` 后结束调试会话，交回原脚本逐条判分；kernel panic 或超时也结束等待，让原检查失败。适配器不制造输出、不改分数，另保存每项 QEMU 原始日志。

第一版自定义等待用例把栈保护页地址误写为 0x7fff0000；按本实验 256 页即 1 MiB 用户栈，纠正为 0x7ff00000 后通过。没有通过放宽代码的缓冲区检查来使测试通过。

## 测试与复现

环境为 WSL Ubuntu、GCC 14.2.0、QEMU 10.2.1、OpenSBI 1.8；独立测试固定单核、128 MiB RAM。在仓库 code 目录执行：

```sh
make -j4
python3 tools/b_tests/run.py
python3 tools/b_tests/run.py --cases b_mm --logs ../report/logs/lab5-b/mm-stress
B_GRADE_LOGS="$PWD/../report/logs/lab5-b" make grade \
  'GDB=python3 tools/b_tests/grade_gdb.py' \
  'QEMU=qemu-system-riscv64 -kernel bin/ucore.img'
```

run.py 在独立临时副本加入用户测试和 mm 探针，正常内核没有测试钩子。每项必须同时看到用例完成标记与 `init check memory pass.`；意外 panic、超时或只有用户 pass 都不算成功。看到完成标记后运行器终止仍在 idle 循环中的 QEMU，日志中的 signal 15 是这种正常结束方式。

| 测试 | 验证内容 | 结果 |
| --- | --- | --- |
| hello、testbss | A 的首个用户启动及大 BSS 装载回归 | PASS |
| forktest | 32 子进程、任意等待、无剩余孩子、页数恢复 | PASS |
| exit | fork 双返回值、负退出码回传、指定及重复等待 | PASS |
| yield、spin | 主动让出、时钟抢占、延迟终止与回收 | PASS |
| waitkill、forktree | 等待者被 kill、孤儿/僵尸接管、多级亲属链 | PASS |
| b_lifecycle | 数据/BSS/栈隔离、非子进程、错误缓冲区及重复回收 | PASS |
| b_oom | 24 MiB BSS 导致复制中途内存不足；连续失败后父地址空间可用；回收孩子后再次 fork 成功 | PASS |
| b_mm | CLONE_VM 引用、独立物理页、只读权限、映射空洞、清理后页数恢复 | PASS |
| 分配器专项 | 多种大小、交错释放、存活数据和空闲页数量恢复 | PASS |
| 完整 make grade（上述适配参数） | 原脚本 13 个用户程序及创建/系统调用/控制检查 | **130/130** |

证据：[十一项结果 JSON](logs/lab5-b/results.json)、[测试摘要](logs/lab5-b/b-tests.log)、[完整评分](logs/lab5-b/grade.log)、[mm/分配器专项](logs/lab5-b/mm-stress/results.json)。A 的原报告与原始日志单独保留。

## OS 原理与实验认识

进程控制块与 trapframe 把进程状态、地址空间和 CPU 现场落实为可检查的数据。fork 需要建立清晰的资源所有权并构造双返回现场；exit/wait 把停止执行和最终回收分成两步，通过亲属链和唤醒协调。空闲页检查能发现仅看用户输出无法识别的资源滞留，失败路径测试则验证资源不足后的系统可继续使用。

本次覆盖单核 Lab5 的普通 fork、共享 mm 基础路径及生命周期，没有扩展多核同步、COW、文件描述符继承或完整信号机制。A 的双 GDB 记录保留在其报告；B 结果来自实际 QEMU 用户程序、内核断言和官方判分。交付保留文本日志，没有伪造终端截图。代码和报告通过 codex/lab5-b-process 分支向小组 lab5 发起 PR。
