# Lab 6 模块三提示词 · 田茂炜 2412784

对话中提供了双人分工、A 的验收结果、课程链接与仓库地址，随后补充“已上传到kujo的github”。下面是 Codex 根据交接内容、指导书与实际接口整理的完整复现提示词。它概括了本次实现和验证的任务，未将整理内容当作用户逐字输入。

> 以 KujoEnzo/OS2026 的 lab6 分支提交 8b4830c 为起点，完成模块三。先读 kern/schedule 的 sched.h、sched.c、default_sched.h，核对 proc.h、alloc_proc、libs/skew_heap.h 和 tools/test_lab6.c。保留 A 的 RR 代码与通用调度流程。在 default_sched_stride.c 的 lab6 function3 处把 YOUR CODE 换成 2412784，实现 proc_stride_comp_f、stride_init、stride_enqueue、stride_dequeue、stride_pick_next 和 stride_proc_tick，导出名称为 stride_scheduler 的 stride_sched_class。在 sched_init 中选用它。
>
> 使用 PCB 内嵌的 lab6_run_pool 建最小斜堆。比较器从节点还原 PCB，返回 -1、0 或 1。用 32 位无符号差值处理跨零回绕，说明半区间前提。初始化空堆、计数和时间片上限。禁止重复入队，只重置耗尽或越界的时间片。插入、删除均接收新的堆根，同步 rq、proc_num 和节点链接。空堆返回 NULL。非空时选堆根，按 BIG_STRIDE 除以优先级更新累计值，优先级零按一处理，保证步长至少一。由 schedule 随即出队。tick 耗尽时置 need_resched，避免负数。
>
> 使用 WSL 和 QEMU 验证两个策略，独立检查空队、单节点、非根删除、优先级边界、回绕、时间片及多次选择的分配次数。保留原版 priority.c、评分脚本及注入器，记录真实 make grade 输出。比较 RR 与 Stride，以原始 acc 和调度次数分别分析短窗口误差和长期比例，延长观察只在临时副本做。报告写出规格、接口核对、推导、遇到的问题、解决办法、对应的 OS 知识和未涉及内容。
