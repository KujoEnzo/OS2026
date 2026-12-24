# Lab 6 实验报告 · 进程调度

实验先将调度时机和进程生命周期接入统一框架，再分别用 RR 和 Stride 选择进程。两种策略共用时钟中断、调度入口、PCB 与上下文切换路径。用相同的 `priority` 负载比较等份轮转和按优先级分配的差异。

| 分工 | 当前材料 | 验证状态 |
| --- | --- | --- |
| 郝煦享 2412695 · 模块一、二 | [框架分析、流程图、RR 与测试](a-report.md) · [提示词](prompt.md) | [原版 RR 用例](logs/lab6-a/rr-check.log)通过，[五个子进程](logs/lab6-a/priority.log)的循环计数比约为 1∶1∶1∶1∶1。 |
| 田茂炜 2412784 · 模块三 | Stride 实现、比例推导、独立实验和全量评分待接入 | 当前[完整构建](logs/lab6-a/grade-link.log)缺少 `stride_sched_class`，未产生总分。 |

[小组分工与接口约定](division.md) · [课程任务](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_1_exercises.html) · [实验报告要求](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_5_labs_requirement.html)
