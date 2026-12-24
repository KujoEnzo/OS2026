# Lab 6 提示词记录 · A 郝煦享 2412695

模块三另见 [B 的 Stride 提示词](b-prompt.md)。

本次用户提供了[指导书目录](http://oslab.mobisys.top/lab2026/_book/lab6)和[小组仓库](https://github.com/KujoEnzo/OS2026)，原文如下。

> 本地wsl/OS2026 根据指导书、git仓库、本地仓库完成一份双人分工，并完成我那一份。先做分工

以下是根据本次指令、课程要求和代码接口细化的完整实现提示词，供本次实现与后续复现使用。它们由 Codex 整理，用户只输入了上面的任务。前序实验沿用小组 [Lab 5 的提示词和规格](https://github.com/KujoEnzo/OS2026/blob/96c7d9d3caf1d2b7ebda80c911aec3295f73f556/report/prompt.md)及已验证实现。

## 公共回填

在课程 lab6.zip 的 lab6_new 上工作，保留 Lab 6 的头文件、启动流程、调度框架、两个新系统调用和测试。以小组 lab5 提交 96c7d9d 为参照，迁移物理页分配、页表、地址空间、上下文切换、异常入口、用户系统调用 ABI、进程创建与退出回收、ELF 装载。保留已有作者标记。逐项检查没有占位提示但仍缺少的函数。不要用旧版覆盖新调度框架，不改评分器、断言或用户测试。先做干净构建，再在 QEMU 跑用户程序验证。

## 模块一 · 任务一

在 kern/process/proc.c 的 alloc_proc 保留原有内存申请失败处理、清零、状态、PID、页目录及链表初始化。在 lab6 function1-1 处保留注释并填学号 2412695。使 rq 为空，run_link 自环，time_slice 为 0，使用 skew_heap_init 初始化 lab6_run_pool，lab6_stride 为 0，lab6_priority 为 1。构造阶段不入队。确认实际 proc_struct 与上述字段匹配。

## 模块一 · 任务二

在 kern/trap/trap.c 保留 lab6 function1-2 标记并填学号 2412695。沿用原有中断和异常分支。IRQ_S_TIMER 每次都设置下一次事件并累加 ticks，只有 current 有效时才调用 sched_class_proc_tick(current)。时间片由调度类扣减，切换留给 trap 的用户态返回路径。去掉早期实验每 100 tick 结束测试的行为，确保开启 DEBUG_GRADE 时 priority 能运行超过 2000 毫秒。

## 模块一 · 调度与理解

依据 kern/schedule/sched.h 和 sched.c 补齐 schedule。保护单核临界区，清当前重调度标志，可运行者经框架重新入队，经 pick_next 选中后只出队一次。空队列回退到 idle，更新 runs，仅在切换目标改变时调用 proc_run。保留原有 sched_init、wakeup_proc 和策略包装器。按真实调用链解释五个回调、队列与 Lab 5 的差异、三处框架函数、启动、时钟触发的流程图和策略切换。

## 模块二 · Round Robin

在 kern/schedule/default_sched.c 的 lab6 function2 处保留注释并填学号 2412695。依据 sched.h、proc.h、list.h 及 tools/test_lab6.c，生成完整 RR_init、RR_enqueue、RR_dequeue、RR_pick_next、RR_proc_tick。导出 default_sched_class，名称为 RR_scheduler。初始化空队列及有效最大时间片。用 run_link 尾插，禁止重复入队，出队恢复自环并清除 rq，准确更新 proc_num。只给耗尽或越界的时间片重新赋值，保留合法余量。选队首但不摘除，空队返回 NULL。节拍扣至零后置 need_resched，不下溢、不撤销已有请求。idle 由框架处理。写可复现的边界测试并运行课程 RR 用例、真实 QEMU 和 make grade，区分局部通过和总评。保留 B 的 Stride 空位，不伪造调度类或测试结果。

## 模块二 · 拓展设计提示词

- 优先级 RR。为每个有效优先级维护独立 FIFO 和非空位图，总数等于各队列长度之和。优先选择最高非空级，同级轮转。定义新进程默认级、动态改级时的移队规则、抢占时机和等待老化上限。测试同级公平、高优先级响应、低优先级最长等待与改级。
- 多核 RR。改为每 CPU 的 current、idle 和运行队列。用自旋锁保护入队、出队、归属与迁移，规定双队列锁顺序。实现 CPU 亲和性、跨核唤醒及重调度中断，空闲核按负载拉取任务。用多核并发唤醒、迁移、退出测试验证无重复执行、无丢失唤醒、计数一致、无死锁。
