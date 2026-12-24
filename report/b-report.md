# Lab 6 模块三 · Stride 调度实验

田茂炜 2412784 · [完整提示词](b-prompt.md) · [实现](../code/kern/schedule/default_sched_stride.c) · [小组报告](report.md)

**结论**　本机两次运行课程评分脚本均得 [60/60](logs/lab6-b/grade-final.log)。固定权重模拟 15,000 次调度，五个进程得到的调度次数正好是 1∶2∶3∶4∶5。真实 QEMU 中，原版 2 秒程序显示启动偏差，延长到 20 秒后两次均输出 `1 2 3 4 5`。

## 1. 从 RR 到 Stride

[框架](../code/kern/schedule/sched.c)负责何时调度、谁可以入队和实际切换。RR 按进入队列的顺序轮转。Stride 给每个进程保存一个累计值，每次选择累计值最小的进程，随后将其累计值增加一个与权重成反比的步长。权重大的进程每次增加得少，因此较快再次被选中。两者都用 5 tick 的时间片。

### 提示词与实现核对

提示词把模块分成队列维护、选择与记账、时钟和调度类接入四部分，并明确了运行队列的所有权。逐项核对生成代码如下。

| 接口 | 规格与实现核对 |
| --- | --- |
| `proc_stride_comp_f` | 用 `le2proc` 从嵌入的斜堆节点还原 PCB。按模差比较，返回 −1、0、1。[斜堆合并](../code/libs/skew_heap.h)只在结果等于 −1 时选左参数，所以不能直接返回任意负差。 |
| `stride_init` | 将堆根置空，队列长度归零，初始化兼容链表，设置最大时间片。支持课程用例独立初始化队列。 |
| `stride_enqueue` | 断言 `proc->rq == NULL`。保留合法的剩余时间片，耗尽或越界时重置。保存插入返回的堆根，设置进程归属并增加计数。 |
| `stride_pick_next` | 空堆返回 NULL。非空时取根并按权重增加累计值。零权重按 1 算，极大权重导致整除为零时将步长设为 1。 |
| `stride_dequeue` | 核对归属和计数，删除指定节点并接收新堆根，清空旧节点链接和归属，计数减一。 |
| `stride_proc_tick` | 正数时间片减一，到零置 `need_resched`，不清除已有请求。实际切换交由通用框架处理。 |

`sched_init` 绑定 `stride_sched_class`。运行中的进程不在堆内。每次 `pick_next` 增加根的键值后，堆序可能暂时失效。[schedule](../code/kern/schedule/sched.c) 在关中断区间立即摘除该根，合并的两棵子树仍有序。这也解释了为何不能在出队前重复调用选择函数。取根为 O(1)，斜堆插入和删除的摊还开销为 O(log n)。

## 2. 回绕与长期比例

取 `BIG_STRIDE = 0x7fffffffU`。只要同一队列各累计值在未回绕的数轴上跨度小于 2³¹，32 位无符号差 `a - b` 就足以判断先后。零表示相等，差大于 0x7fffffff 表示 a 在前。例如 0xfffffffe 减去 2 得到 0xfffffffc，因此前者先运行。若优先级为零，本次按 1 增加 0x7fffffff，结果回绕为 0x7ffffffd。该情形由[补充用例](../code/tools/stride_cases.c)直接断言。

设进程 i 的优先级为 wᵢ，步长为 dᵢ ≈ B / wᵢ，B 为 BIG_STRIDE。若各进程从相同累计值出发且一直就绪，每轮只增加当前最小值，增加量最多为 B。因此在未取模的数轴上，最大值与最小值的差始终不超过 B。第 i 个进程被选 nᵢ 次后累计增量为 nᵢdᵢ。各累计值一直增长，差值却有上界，所以长期有

```text
nᵢ dᵢ ≈ nⱼ dⱼ
nᵢ / nⱼ ≈ dⱼ / dᵢ ≈ wᵢ / wⱼ
nᵢ / Σnⱼ ≈ wᵢ / Σwⱼ
```

本实验用整数除法，严格比例取决于实际步长。各进程都用完整时间片时，调度次数比也近似 CPU 时间比。频繁阻塞或主动让出会改变这层关系。长期睡眠后携带旧累计值重返队列，也可能破坏半区间前提。这里没有实现唤醒时的虚拟时间校正。

## 3. 实验与偏差

[priority.c](../code/user/priority.c) 创建五个执行相同循环的子进程。下表按父进程回收顺序排列，单位为千次循环。原程序将各自的 acc 除以第一个进程的 acc，再四舍五入。

| 测量窗口 | 权重 1 | 2 | 3 | 4 | 5 | 程序整数比 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| [RR 2 秒，A 的对照](logs/lab6-a/priority.log) | 1116 | 1120 | 1120 | 1112 | 1120 | 1 1 1 1 1 |
| [Stride 2 秒 ①](logs/lab6-b/priority-1.log) | 488 | 824 | 1116 | 1396 | 1684 | 1 2 2 3 3 |
| [Stride 2 秒 ②](logs/lab6-b/priority-2.log) | 500 | 836 | 1108 | 1400 | 1668 | 1 2 2 3 3 |
| [Stride 2 秒 ③](logs/lab6-b/priority-3.log) | 456 | 816 | 1104 | 1376 | 1644 | 1 2 2 3 4 |
| [Stride 20 秒 ①](logs/lab6-b/priority-20000.log) | 3840 | 7520 | 11164 | 14780 | 18372 | 1 2 3 4 5 |
| [Stride 20 秒 ②](logs/lab6-b/priority-20000-repeat.log) | 3896 | 7512 | 11196 | 14868 | 18464 | 1 2 3 4 5 |

**为什么短测偏离理论值？** [alloc_proc](../code/kern/process/proc.c) 把优先级初始化为 1，子进程首次获得 CPU 后才调用 `lab6_setpriority`，因此首次调度都已经按权重 1 记账。[gettime](../code/kern/syscall/syscall.c) 返回 ticks × 10 毫秒，5 tick 约 50 毫秒。2 秒总共只有约 40 个时间片，前五次等额分配影响很大。程序还使用统一的系统时间截止点，每 4000 次循环才检查一次时间。启动开销、采样粒度和取整都会影响结果。

**如何区分实现错误与测量误差？** 保持内核和时间片不变，在临时副本中仅将 MAX_TIME 从 2000 调至 20000。第一次 20 秒实验中，五个 acc 占比分别为 6.90%、13.51%、20.05%、26.55%、33.00%，接近理论的 6.67%、13.33%、20.00%、26.67%、33.33%。此外，[固定权重测试](logs/lab6-b/stride-check.log)在首次入队前就设置好权重，反复选择、出队和入队，记录到 1000、2000、3000、4000、5000 次。循环计数是 CPU 份额的估计值，后者直接测量调度器选择次数。

## 4. 联调问题与复现

- A 阶段[链接日志](logs/lab6-a/grade-link.log)显示缺少 `stride_sched_class`。实现完整对象后，原课程注入器可以同时调用两种策略。[第一次评分](logs/lab6-b/grade.log)和[最终评分](logs/lab6-b/grade-final.log)均为 60/60，脚本没有检查计数比例。
- 切换默认策略后，原 RR 独立检查脚本仍预期启动 RR。[脚本](../code/tools/check_rr.py)现只在临时目录切回 RR，[独立检查](logs/lab6-b/rr-check.log)通过。Stride 增加了空堆、单节点、非根删除、零与极大权重、回绕和时间片检查，未改动课程测试或评分代码。
- [编译日志](logs/lab6-b/build.log)中 `testbss.c` 的越界访问警告来自原测试程序。九个程序均运行到内存回收检查通过，见 [hello](logs/lab6-b/hello.log)、[exit](logs/lab6-b/exit.log)、[yield](logs/lab6-b/yield.log)、[spin](logs/lab6-b/spin.log)、[waitkill](logs/lab6-b/waitkill.log)、[forktest](logs/lab6-b/forktest.log)、[forktree](logs/lab6-b/forktree.log)、[testbss](logs/lab6-b/testbss.log) 和 [matrix](logs/lab6-b/matrix.log)。

从仓库根目录进入 WSL 执行以下命令。评分时为本机 OpenSBI 补充内核参数，临时目录单独分配，避免和其他评分任务共用。

```sh
cd code
make clean && make -j4 build-priority
for i in 1 2 3; do make qemu; done
python3 tools/check_rr.py
python3 tools/check_stride.py
python3 tools/check_stride.py --long
make grade GRADE_TMP="$(mktemp -d /tmp/grade-lab6-b-XXXXXXXX)" GDB=gdb-multiarch 'QEMU=qemu-system-riscv64 -kernel bin/ucore.img'
for p in hello exit yield spin waitkill forktest forktree testbss matrix; do
    make -j4 "build-$p" && make qemu || break
done
```

## 5. 与操作系统原理的联系

RR 体现同一就绪队列中的轮转公平，Stride 将公平定义为长期服务量与权重成比例。权重决定服务份额，优先级低的进程仍有机会运行。时钟中断提供抢占时机，斜堆决定候选者，进程切换负责恢复现场。单核关中断可以保护此处的队列，多核还需要并发同步、处理器亲和性和负载均衡。该实验也未处理优先级反转、实时截止期保证或 CFS 的实际运行时间记账。
