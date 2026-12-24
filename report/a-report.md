# Lab 6 · 调度框架与 Round Robin

郝煦享 · 2412695 · 模块一、二

**实验结论**　五个持续计算的进程按队列顺序轮转。GDB 记录到每个进程运行 5 个时钟节拍后换人。一次未连接调试器的 QEMU 实验中，优先级从 1 到 5 的五个子进程，循环计数占比都在 19.90% 到 20.04% 之间。独立的课程 RR 用例通过。全量评分需要 B 的 Stride 实现。

[任务与分工](division.md) · [完整提示词和前序实验来源](prompt.md) · [GDB 日志](logs/lab6-a/trace-gdb.log) · [QEMU 日志](logs/lab6-a/priority.log)

## 一、实验思路与规格

这次实验要分别回答三个问题。内核何时需要重新分配 CPU，哪些进程有资格参加选择，以及在这些进程中谁先运行。前两项由中断、进程状态和通用框架共同决定，第三项由调度类决定。先让公共路径工作，再实现 RR，最后由 B 复用这条路径实现 Stride，便能用同一负载比较两种策略。

| 工作 | 输入和约束 | 可观察的结果 |
| --- | --- | --- |
| 公共回填 | 使用[正式骨架](http://oslab.mobisys.top/lab2026/lab6.zip)及[小组 Lab 5 已合并版本](https://github.com/KujoEnzo/OS2026/tree/96c7d9d3caf1d2b7ebda80c911aec3295f73f556/code)，保留新调度接口与测试 | 页分配、页表、VMA 自检成功，用户程序可装载、创建子进程并完整回收 |
| 任务一 | `alloc_proc` 保留原字段初始化，新进程还没有运行队列归属 | 链表自环、堆节点无父子、优先级为 1，首次入队补足时间片 |
| 任务二 | S 态时钟中断每次重新设定事件并累加一次 `ticks` | 非空 `current` 收到一次统一节拍，时间片耗尽时从适当的返回路径请求调度 |
| 任务三 | 跟踪启动、唤醒、选择和切换 | 能解释五个回调的调用者与顺序，区分就绪进程、当前进程和 idle |
| RR | 进程从队尾加入，从队首选择，余量有效时保留 | 不重复挂链、不重复摘链，空队列可回退，CPU 密集任务等份轮转 |

[提示词](prompt.md)按函数位置、允许使用的数据结构、状态约束和验收方法组织。要求先检查骨架缺失的依赖，再验证局部接口，最后用不会主动让出 CPU 的子进程验证抢占。这样可以区分链表操作成功和真实时钟调度成功。

### 从已有实验迁移

骨架解压目录为 `lab6_new`。把它作为 `code/` 导入后，从小组 Lab 5 已提交实现迁移 Best-Fit 物理页分配、地址空间复制和销毁、SLOB 空闲页回收、Sv39 启动映射、上下文切换、异常保存与恢复、系统调用、ELF 装载和进程生命周期。新版本保留 `gettime_msec` 和 `lab6_setpriority` 两条系统调用路径。用户态沿用 RV64 寄存器传参，内核按完整调用号检查分发表。

[页表代码](../code/kern/mm/pmm.c)沿用小组在 Lab 5 对 Sv39 的修正。中间项只指向下一级页表，U、A、D 保持清零，用户访问权限设置在叶子项。`check_pgdir` 相应验证中间项的保留位和叶子权限。启动页表临时映射物理 PC，保证写入 `satp` 后能跳转到高地址。课程 `tools/grade.sh`、`inject.py`、`test_lab6.c/h` 和用户测试程序均保持原样。

### PCB 与时钟更新

[alloc_proc](../code/kern/process/proc.c) 申请 PCB 失败时直接返回 `NULL`。原有清零、`PROC_UNINIT`、PID 为 −1、启动页表、全局链表和哈希节点初始化均保留。新增的 `rq = NULL` 表示尚未入队，`list_init` 让 `run_link` 自环，`time_slice = 0` 表示首次入队需要时间片。`skew_heap_init` 清除三个堆指针，`lab6_stride = 0`，`lab6_priority = 1`。建立父子关系并唤醒后才有资格进入就绪队列。

[interrupt_handler](../code/kern/trap/trap.c) 在 `IRQ_S_TIMER` 中依次调用 `clock_set_next_event()`、执行 `ticks++`，然后在 `current != NULL` 时调用 `sched_class_proc_tick(current)`。其他中断分支仍各自处理。框架给普通进程调用策略的 `proc_tick`，对 idle 只设置重调度标志。这样定时器不需要了解链表、斜堆或优先级。

## 二、调度框架六问

### 1. 五个回调何时执行

[调度类定义](../code/kern/schedule/sched.h)把策略操作放在一张函数指针表中，`name` 用于打印实际选择的类。调用方依赖回调的约定，换策略时无需在中断和进程管理代码中增加算法分支。

| 回调 | 触发点 | RR 的职责 |
| --- | --- | --- |
| `init` | `sched_init` 绑定类后调用一次 | 建立空表，清零计数与堆根，设定时间片上限 |
| `enqueue` | 唤醒非当前进程，或调度时当前进程仍可运行 | 尾插，维护归属和计数，修正无效时间片 |
| `pick_next` | `schedule` 需要候选者 | 读取队首，空表返回 `NULL`，不移动节点 |
| `dequeue` | 框架选出了非空候选者 | 摘除候选者，清空归属并减少计数 |
| `proc_tick` | 非 idle 当前进程收到时钟节拍 | 扣减剩余时间片，耗尽时置位 `need_resched` |

### 2. 运行队列和全局进程表有什么区别

[小组 Lab 5 的 sched.c](https://github.com/KujoEnzo/OS2026/blob/96c7d9d3caf1d2b7ebda80c911aec3295f73f556/code/kern/schedule/sched.c) 没有独立的 `struct run_queue`，调度时从 `proc_list` 循环查找 `PROC_RUNNABLE`。全局表还承担进程管理职责，包含等待者和僵尸进程。Lab 6 保留这张表，同时用 `run_link` 维护等待 CPU 的进程。处于执行状态的进程可以标为 `PROC_RUNNABLE`，运行时已被摘出等待队列。

新队列的 `proc_num` 记录排队数，`max_time_slice` 给出上限。RR 使用 `run_list`，尾插和读队首均为 O(1)。Stride 要找累计 stride 最小者，使用 `lab6_run_pool` 作为斜堆根，可以直接读最小节点。两种表示共用一个接口，运行时由所选策略维护相应结构，同一个进程无须同时挂两份。

### 3. 三个框架函数怎样配合

- [sched_init](../code/kern/schedule/sched.c) 初始化定时器链表，选定类，指向全局队列 `__rq` 并调用 `init`。Lab 5 无需绑定策略或构造独立的运行队列。
- `wakeup_proc` 在关闭本地中断的区间内把进程改为可运行，清空 `wait_state`。Lab 6 还要将非当前进程交给 `enqueue`。已经可运行的进程只触发提示，避免重复入队。
- `schedule` 关闭本地中断，清除当前调度请求，把仍可运行的普通进程交回策略，然后选择并摘除下一个进程。无候选者时选择 idle，递增选中者的 `runs`，只有目标不同时才调用 `proc_run`。切换前保存的中断状态在对应执行流恢复后还原。

若把 Lab 5 的 `schedule` 原样复制进来，选择仍靠扫描全局表。唤醒时加入新队列的节点就失去了匹配的出队操作，`proc_num` 和 `rq` 会过期，RR 的时间片也无法在重新入队时正确补充。这个错误可能被单进程的 `hello` 掩盖。

### 4. 从内核入口到第一次调度

[汇编入口](../code/kern/init/entry.S) 保存 hart 和 DTB 地址，启用 Sv39，设置栈后跳到 [kern_init](../code/kern/init/init.c)。内核清 BSS、初始化控制台、读设备树、建立物理内存管理，再初始化中断控制器、异常向量和虚拟内存。接着调用 `sched_init → proc_init → clock_init → intr_enable → cpu_idle`。其中 `sched_class = &default_sched_class` 把 RR 的五个函数地址交给框架。调度器先于 `proc_init` 就绪，创建 init 线程时 `wakeup_proc` 才能使用已初始化的队列。idle 初始标志为 1，进入空闲循环后即可调度 init。

### 5. 一次调度的完整路径

```mermaid
flowchart TD
    T["S 态时钟中断"] --> I["设下一次事件，ticks 加一"]
    I --> C{"current 有效？"}
    C -- 否 --> R["返回原执行流"]
    C -- 是 --> P["sched_class_proc_tick"]
    P --> D{"当前是 idle？"}
    D -- 是 --> F["置 need_resched"]
    D -- 否 --> K["RR_proc_tick 扣减时间片"]
    K --> E{"时间片耗尽？"}
    E -- 是 --> F
    E -- 否 --> H{"本次从用户态进入？"}
    F --> H
    H -- 否 --> L["返回内核，idle 循环检查标志"]
    H -- 是 --> X{"有退出请求？"}
    X -- 是 --> EX["do_exit 变为僵尸"]
    X -- 否 --> N{"need_resched 已置位？"}
    N -- 否 --> R
    N -- 是 --> S["schedule 关中断，清标志"]
    L -- "idle 请求调度" --> S
    EX --> S
    Y["do_yield 置位后返回 trap"] --> H
    W["do_wait 无可回收子进程，进入睡眠"] --> S
    S --> A{"当前可运行且非 idle？"}
    A -- 是 --> Q["enqueue 到队尾"]
    A -- 否 --> B["pick_next"]
    Q --> B
    B --> M{"有候选？"}
    M -- 是 --> O["dequeue 摘除候选"]
    M -- 否 --> Z["选 idle"]
    O --> V["增加 runs"]
    Z --> V
    V --> G{"目标改变？"}
    G -- 是 --> U["proc_run 切换页表和上下文"]
    G -- 否 --> J["恢复本执行流的中断状态"]
    U -- "原执行流再次恢复" --> J
```

`need_resched` 把发出请求与真正切换分开。进入中断时还在处理保存的现场，时钟只负责记账。来自用户态的 trap 先检查退出请求，再检查重调度请求。内核态中断返回时不会任意切断临界区。等待和退出还可以在状态更新后直接调用 `schedule`。

### 6. 怎样切到 Stride

[default_sched.h](../code/kern/schedule/default_sched.h) 已声明两个调度类。B 在 `default_sched_stride.c` 实现比较器与五项策略操作，导出名为 `stride_sched_class` 的对象，在 `sched_init` 中选用该对象并重新编译。核对启动输出为 `stride_scheduler`，再跑相同的五进程负载。当前版本在启动时绑定策略，若要求运行中动态切换，还需先同步并迁移旧队列中的等待者。

## 三、Round Robin 的关键操作

[RR 实现](../code/kern/schedule/default_sched.c)的核心约束是同一个等待者只出现一次。`RR_init` 调用 `list_init` 并设置 `MAX_TIME_SLICE = 5`。课程用例直接用全零队列调用 `init`，所以初始化函数本身也必须给出有效上限。

- **加入和离开。** 入队前断言 `rq == NULL` 且 `run_link` 自环。`list_add_before` 把节点放在哨兵前，即队尾。随后设置归属并增加计数。出队前核对归属、非空节点和正计数。`list_del_init` 摘下节点并恢复自环，然后清空 `rq`、减少计数。
- **读取队首。** 空表返回 `NULL`。非空时用 `list_next` 读取第一个节点，用 `le2proc(..., run_link)` 找到 PCB。连续两次选择应得到同一指针，只有框架调用 `dequeue` 才摘链。
- **更新时间片。** 入队只重置小于等于 0 或大于上限的时间片。一次主动让出后若还剩 2 个节拍，再次运行仍有 2 个。`proc_tick` 只对正值做减法，归零时置位请求，再次收到节拍仍为 0。已有的重调度请求由 `schedule` 消费。
- **空闲进程。** 包装函数跳过 idle 的入队和普通时间片处理，空队列时再让它运行。只有一个可运行进程时，入队、选中、摘链仍要完成，可以省掉同一进程间的上下文切换。

### 时间片与性能

在该 QEMU 配置中，时钟每次向后安排 100000 个计时单位，按 10 MHz 约为 10 ms，系统调用也按每 tick 10 ms 换算。默认时间片约 50 ms。若 5 个进程持续就绪，忽略切换开销，一个刚用完时间片的进程通常还要等约 4 × 50 = 200 ms。这个估计假设没有阻塞和新进程插入。

RR 的顺序清晰，队列操作开销固定，持续可运行的进程轮流得到机会。它不区分优先级或任务预计长度。缩短时间片会改善交互响应，也会增加寄存器、页表切换与缓存扰动。放大时间片可以摊薄这些成本，短作业排在长作业后面时却要等得更久。

### 拓展思考

支持优先级 RR 时，可在提示词中规定每级一条 FIFO、同级轮转、跨级选择和老化上限，并加入修改优先级后移动节点的测试。当前代码只有一份全局队列和 `current`，关闭本地中断无法阻止另一颗 CPU 并发修改链表。多核版本需要每核状态、队列锁、跨核唤醒、负载均衡和明确的迁移锁顺序。[两份扩展提示词](prompt.md)给出了检查项。

## 四、实测与复现

在 WSL 中使用 RISC-V GCC 10.2.0、QEMU 6.2.0、OpenSBI 0.9，单 hart，128 MiB 内存。以下命令从本分支根目录开始。

```sh
cd code
make clean
make -j4
make qemu
python3 tools/check_rr.py
```

### 课程 RR 用例和边界条件

[独立检查脚本](../code/tools/check_rr.py)在临时目录复制源码，把原版 [test_lab6.c](../code/tools/test_lab6.c) 和[补充用例](../code/tools/rr_cases.c)一起编译。在 `proc_init` 后执行原版 `test_lab6_rr_scheduler` 和额外断言，再运行 `spin`。本次只调用 RR 用例，链接器可回收未调用的 Stride 测试段。正式源码和评分注入器没有测试钩子。

[实际日志](logs/lab6-a/rr-check.log)中记录了以下输出。

```text
sched class: RR_scheduler
[Test RR Scheduler] PASS
[RR] PCB, FIFO, remaining slice, expiry and empty queue passed.
```

额外检查包含 idle 的初始字段、init 的首次入队、空队列、双进程 FIFO、只选择不摘除、负值和过大时间片、保留剩余时间片、归零后多一次 tick、重新入队和清空队列。另在临时副本中将第一次 `rr->enqueue(&q, &a)` 连续执行两次。第二次命中 `proc->rq == NULL && list_empty(&proc->run_link)` 断言。[负例日志](logs/lab6-a/duplicate.log)中的 panic 是故意触发的失败，正常测试没有这次重复操作。

### 定量对照

[priority.c](../code/user/priority.c)的父进程创建五个子进程。每个子进程设置自己的优先级，循环计算并定期读取系统时钟，超过 2000 ms 后把累计次数交给父进程。下表取自[未连接 GDB 的运行](logs/lab6-a/priority.log)。

| PID | 优先级 | 累计循环次数 | 占五者总计的比例 |
| --- | --- | ---: | ---: |
| 3 | 1 | 1,116,000 | 19.97% |
| 4 | 2 | 1,120,000 | 20.04% |
| 5 | 3 | 1,120,000 | 20.04% |
| 6 | 4 | 1,112,000 | 19.90% |
| 7 | 5 | 1,120,000 | 20.04% |

五个子进程都在所读时钟为 2010 ms 时结束，程序打印 `sched result: 1 1 1 1 1`。这些占比来自相同负载的循环计数，只能近似反映 CPU 份额。程序每隔 4000 次循环才读时钟，最终比值还做了整数舍入。优先级设置已生效，但 RR 只根据入队顺序和时间片运行。开启 `DEBUG_GRADE` 的[独立运行](logs/lab6-a/priority-debug.log)也能越过第 100 个 tick 完成回收。

### GDB 观察到的切换

在 `code/` 中执行 `make build-priority` 和 `make debug`，再从第二个终端的同一目录执行以下命令。

```sh
gdb-multiarch -batch -nx -x tools/rr_trace.gdb bin/kernel
```

[脚本](../code/tools/rr_trace.gdb)等到父进程 PID 2 进入 `do_wait`，在 `RR_proc_tick` 入口采样 30 次。此时还没有执行本次减法，所以余量从 5 显示到 1。[GDB 记录](logs/lab6-a/trace-gdb.log)和[该次 QEMU 输出](logs/lab6-a/trace-qemu.log)独立保存。

| tick 区间 | 2–6 | 7–11 | 12–16 | 17–21 | 22–26 | 27–31 |
| --- | --- | --- | --- | --- | --- | --- |
| 当前 PID | 3 | 4 | 5 | 6 | 7 | 3 |
| 就绪队列长度 | 4 | 4 | 4 | 4 | 4 | 4 |

进程 3 在另外四个进程都获得一次时间片后再次运行，形成完整的一轮。调试器会改变实际耗时，因此上面的份额计算使用另一轮未调试的结果。

### 其他用户程序

```sh
for name in hello exit yield forktest forktree waitkill spin testbss matrix
do
    make -j4 build-"$name" && make qemu || break
done
```

九个程序均运行到 `init check memory pass.`。退出前还会断言 init 无子进程、进程数回到 2 且空闲页数量恢复。

| 用例与原始日志 | 观察 |
| --- | --- |
| [hello](logs/lab6-a/hello.log)、[exit](logs/lab6-a/exit.log)、[yield](logs/lab6-a/yield.log) | 首个用户进程启动，父进程回收到正确退出值，连续五次让出后均返回 |
| [forktest](logs/lab6-a/forktest.log)、[forktree](logs/lab6-a/forktree.log) | 前者创建并回收 32 个子进程，后者打印 31 个树节点 |
| [spin](logs/lab6-a/spin.log)、[waitkill](logs/lab6-a/waitkill.log) | 自旋子进程没有主动让出 CPU，父进程仍能恢复执行并终止它。等待中的父进程和另一自旋进程也能被终止 |
| [testbss](logs/lab6-a/testbss.log)、[matrix](logs/lab6-a/matrix.log) | BSS 检查后故意越界，进程退出并回收。矩阵负载中 21 个工作进程均完成 |

### 当前 make grade 的真实输出

```text
lab6 injection complete
priority:                gmake build-priority failed
make: *** [Makefile:262: grade] Error 1
```

[原始输出](logs/lab6-a/grade.log)对应的 `make grade` 返回码为 2。在生成的临时目录执行 `make -C /tmp/lab6_grade build-priority 'DEFS+=-DDEBUG_GRADE'`，可见[链接器报告](logs/lab6-a/grade-link.log)缺少 `stride_sched_class`。课程[注入脚本](../code/tools/inject.py)将 RR 和 Stride 两个测试放在同一个 `sched_init` 中，缺任一个类都会在启动前停止。**本阶段没有正式得分。**

B 实现 Stride 并切换调度类后，应核对启动类名、优先级比例，再运行完整评分。课程脚本固定使用 loader，本机的兼容命令如下，合并后仍需实际验证。

```sh
make clean
make -j4 build-priority
make qemu
make grade GDB=gdb-multiarch 'QEMU=qemu-system-riscv64 -kernel bin/ucore.img'
```

[评分脚本](../code/tools/grade.sh)分别检查 RR 10 分、Stride 10 分、用户程序流程 30 分和内核启动自检 10 分。它核对设置优先级和回收等输出，未核对五个进程的计数比例，因此还需独立记录 `priority` 输出。

## 五、实现过程中的问题与修正

| 现象 | 定位和处理 |
| --- | --- |
| [原始骨架编译失败](logs/lab6-a/starter-build.log) | `free_list`、`nr_free` 未声明，部分 trap 函数也未实现。按前序实验回填后，链接又暴露出缺失的 `schedule` 和 `default_sched_class`。补齐框架和 RR 后可[干净构建](logs/lab6-a/build.log)。 |
| 旧时钟逻辑会破坏时间片 | 检查迁移代码时发现 Lab 5 每 tick 直接请求切换，早期 `print_ticks` 还会在 `DEBUG_GRADE` 下于 100 tick 触发 panic。删除旧终止分支，统一交给调度类记账，实测连续 5 tick 才换进程。 |
| [原版 make qemu 停在 OpenSBI](logs/lab6-a/loader-before.log) | 只用 loader 时 `Domain0 Next Address` 为 0。改用 `-kernel bin/ucore.img` 后为 `0x80200000`，正常进入内核。用户程序全部回收、内存断言通过后调用 `sbi_shutdown` 结束本次虚拟机运行，避免 init 空转。 |
| 一次交叉编译器内部错误 | GCC 10.2.0 在构建 `yield` 时于 `peephole2` 优化阶段崩溃。原失败日志被重跑覆盖，保留了[相同源码的成功重编译记录](logs/lab6-a/yield-rebuild.log)。九项回归均通过，未确定崩溃根因。`testbss.c` 的数组越界警告来自课程设计的异常用例，保持原样。 |

## 六、与操作系统原理的联系

| 原理 | 实验中的对应关系与限制 |
| --- | --- |
| 机制与策略分离 | `schedule` 管理何时换人和怎样切换，`sched_class` 决定排队及选择方式。当前只支持启动时绑定。 |
| 抢占、阻塞与主动让出 | 时钟耗尽、`wait` 睡眠和 `yield` 最终汇入调度入口。睡眠者不参加选择，主动让出的进程仍可运行。 |
| 上下文切换 | trapframe 保存中断现场，`switch_to` 保存跨函数调用需要保持的内核寄存器，`proc_run` 切换页表。选中同一进程时无需执行完整切换。 |
| 公平性 | RR 分配相同长度的运行机会，优先级调度追求按权重分配。时间片公平不能保证任务同时完成，也不能保证相同周转时间。 |

本阶段尚未覆盖多核负载均衡、处理器亲和性、实时系统的截止期保证、优先级反转与优先级继承，也没有测试多级反馈队列。扩展实验和 Stride 的具体实现范围见[分工](division.md)。
